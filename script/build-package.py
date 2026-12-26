import argparse
import datetime
import json
import os
import platform
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
from contextlib import ExitStack

RootPath = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DataPath = os.path.join(RootPath, "source", "data")
ShaderSourcePath = os.path.join(RootPath, "source", "code", "shaders")
ShaderBinaryPath = os.path.join(DataPath, "shaders")
ShaderFormats = "opengl3,spirv"
VersionHeaderPath = os.path.join(RootPath, "source", "code", "common", "version.h")
HostSystem = platform.system()
IsWindows = HostSystem == "Windows"
IsMac = HostSystem == "Darwin"
ExeSuffix = ".exe" if IsWindows else ""
GuiExecutable = "aamp" + ExeSuffix
# The CLI reads no data, so its package has the executable only
CliExecutable = "aamp-cli" + ExeSuffix
# The GUI package has the executable and the data in one directory, except on macOS where both are in an app bundle
BundlePath = "aamp.app"
GuiExecutablePath = BundlePath + "/Contents/MacOS/aamp" if IsMac else GuiExecutable
GuiDataPath = BundlePath + "/Contents/Resources" if IsMac else ""
PkName = "aamp.pk"
AddonPath = "addons/"
ManifestPath = os.path.join(RootPath, "script", "build-package.json")

IsX64 = platform.machine().lower() in ("amd64", "x86_64")

# Each variant pairs a package directory suffix with extra bam arguments. The default macOS build runs on legacy CPUs.
Variants = [("", [])]
if not IsMac:
	Variants.insert(0, ("-legacy-cpu", ["option=arch:sse4"]))

def GetPlatformName():
	# macOS is the only platform packaged for more than one CPU architecture
	if IsMac:
		return "macos-x64" if IsX64 else "macos-arm64"
	return HostSystem.lower()

def ReadVersion():
	try:
		with open(VersionHeaderPath, encoding="ascii") as File:
			Header = File.read()
	except OSError as Error:
		sys.exit("error: could not read '%s': %s" % (VersionHeaderPath, Error))
	Numbers = []
	for Name in ("A_VERSION_MAJOR", "A_VERSION_MINOR", "A_VERSION_PATCH"):
		Match = re.search(r"^\s*#\s*define\s+%s\s+(\d+)\s*$" % Name, Header, re.MULTILINE)
		if Match is None:
			sys.exit("error: %s number not found in '%s'" % (Name, VersionHeaderPath))
		Numbers.append(Match.group(1))
	return "v" + ".".join(Numbers)

def GetBamCommand(Target):
	Bam = os.path.join(RootPath, "framework", "tools", "bam.exe") if IsWindows else "bam"
	Command = [Bam]
	if Target is not None:
		Command.append("target=" + Target)
	return Command

def GetBamFlags():
	return ["--win-msvc-mode"] if IsWindows else []

class Tee:
	# Writes text to a console stream and the log of the run
	def __init__(self, Stream, LogFile):
		self.Stream = Stream
		self.LogFile = LogFile

	def write(self, Text):
		self.Stream.write(Text)
		self.LogFile.write(Text.replace("\n", os.linesep).encode("utf-8", "replace"))
		self.LogFile.flush()
		return len(Text)

	def flush(self):
		self.Stream.flush()
		self.LogFile.flush()

	def WriteBytes(self, Data):
		self.Stream.flush()
		self.Stream.buffer.write(Data)
		self.Stream.buffer.flush()
		self.LogFile.write(Data)
		self.LogFile.flush()

def OpenLog():
	LogDirectory = os.path.join(RootPath, ".workspace", "package", "log")
	os.makedirs(LogDirectory, exist_ok=True)
	LogPathname = os.path.join(LogDirectory, "build-package-%s.log" % datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
	LogFile = open(LogPathname, "wb")
	sys.stdout = Tee(sys.stdout, LogFile)
	sys.stderr = Tee(sys.stderr, LogFile)
	print("Log: %s" % LogPathname)

def Run(Arguments):
	# Output of the tools goes to the log too
	Process = subprocess.Popen(Arguments, cwd=RootPath, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
	while True:
		Data = Process.stdout.read1(65536)
		if not Data:
			break
		sys.stdout.WriteBytes(Data)
	Process.wait()
	if Process.returncode != 0:
		sys.exit(Process.returncode)

def BuildShaders(Target, ToolPath):
	# Build the shader compiler separately from the packaged executables.
	os.makedirs(ToolPath)
	Run(GetBamCommand(Target) + ["config=optimized", "unit=shadercompiler", "postcopy=" + ToolPath] + GetBamFlags())
	Compiler = os.path.join(ToolPath, "shadercompiler" + ExeSuffix)
	if not os.path.isfile(Compiler):
		sys.exit("error: bam did not produce '%s'" % Compiler)
	Run([Compiler, "-q", "-f=" + ShaderFormats, "-o=" + os.path.relpath(ShaderBinaryPath, RootPath), os.path.relpath(ShaderSourcePath, RootPath)])

def CompileExclude(Pattern):
	# Matches a data path or a directory above it, ** matches any number of directories and * and ? match within one name
	Segments = Pattern.split("/")
	Regex = ""
	for Index, Segment in enumerate(Segments):
		Last = Index == len(Segments) - 1
		if Segment == "**":
			Regex += ".*" if Last else "(?:[^/]+/)*"
			continue
		for Character in Segment:
			if Character == "*":
				Regex += "[^/]*"
			elif Character == "?":
				Regex += "[^/]"
			else:
				Regex += re.escape(Character)
		if not Last:
			Regex += "/"
	return re.compile(Regex + "(?:/.*)?")

def ListDataFiles(Excludes):
	# List the data files that no exclude pattern matches and the patterns that matched a file
	Files = []
	UsedPatterns = set()
	for Directory, _, Names in os.walk(DataPath):
		for Name in Names:
			Pathname = os.path.join(Directory, Name)
			DataName = os.path.relpath(Pathname, DataPath).replace(os.sep, "/")
			Matches = [Pattern for Pattern, Regex in Excludes if Regex.fullmatch(DataName)]
			UsedPatterns.update(Matches)
			if not Matches:
				Files.append((DataName, Pathname))
	Files.sort()
	return Files, UsedPatterns

def ReadManifest():
	# Map each data directory in the manifest to its add-on pack and list the data files copied as they are next to the packs.
	try:
		with open(ManifestPath, encoding="utf-8") as File:
			Manifest = json.load(File)
	except (OSError, ValueError) as Error:
		sys.exit("error: could not read '%s': %s" % (ManifestPath, Error))

	# Exclude patterns are globs of paths in the data directory that leave the packs
	Excludes = []
	for Pattern in Manifest.get("exclude", []):
		Pattern = Pattern.strip("/")
		if not Pattern:
			sys.exit("error: exclude pattern is empty")
		Excludes.append((Pattern, CompileExclude(Pattern)))
	DataFiles, UsedPatterns = ListDataFiles(Excludes)
	for Pattern, _ in Excludes:
		if Pattern not in UsedPatterns:
			sys.exit("error: exclude pattern '%s' matches no file in '%s'" % (Pattern, DataPath))

	AddonDirectories = {}
	for Addon, Directories in sorted(Manifest["addons"].items()):
		for Directory in Directories:
			Directory = Directory.strip("/")
			Pathname = os.path.join(DataPath, Directory)
			if not Directory or not os.path.isdir(Pathname):
				sys.exit("error: add-on '%s' lists '%s', which is not a directory in '%s'" % (Addon, Directory, DataPath))
			if not any(Name.startswith(Directory + "/") for Name, _ in DataFiles):
				sys.exit("error: add-on '%s' lists '%s', which has no files that are not excluded" % (Addon, Directory))
			for Other, OtherAddon in AddonDirectories.items():
				if Directory == Other or Directory.startswith(Other + "/") or Other.startswith(Directory + "/"):
					sys.exit("error: add-on '%s' lists '%s', which overlaps '%s' of add-on '%s'" % (Addon, Directory, Other, OtherAddon))
			AddonDirectories[Directory] = Addon

	# A loose file is copied with its path from the data directory if it is in it and leaves the packs, else from the repository root
	DataPrefix = os.path.relpath(DataPath, RootPath).replace(os.sep, "/") + "/"
	LooseFiles = []
	for Source in Manifest.get("loose-files", []):
		Source = Source.strip("/")
		Pathname = os.path.join(RootPath, Source)
		if not Source or not os.path.isfile(Pathname):
			sys.exit("error: loose file '%s' is not a file in '%s'" % (Source, RootPath))
		InData = Source.startswith(DataPrefix)
		Name = Source[len(DataPrefix):] if InData else Source
		if InData:
			Addon = next((Addon for Directory, Addon in AddonDirectories.items() if Name.startswith(Directory + "/")), None)
			if Addon is not None:
				sys.exit("error: loose file '%s' is in a directory of add-on '%s'" % (Source, Addon))
			Pattern = next((Pattern for Pattern, Regex in Excludes if Regex.fullmatch(Name)), None)
			if Pattern is not None:
				sys.exit("error: loose file '%s' is excluded by '%s'" % (Source, Pattern))
		if any(Name == Other for Other, _, _ in LooseFiles):
			sys.exit("error: loose file '%s' is listed twice or has the package path '%s' of another loose file" % (Source, Name))
		LooseFiles.append((Name, Pathname, InData))
	return AddonDirectories, LooseFiles, Excludes, ReadLicenses(Manifest["licenses"])

def ReadLicenses(Licenses):
	# Join the license files to one Markdown text, a file with a title is plain text and a file without one is Markdown
	Sections = []
	for Source in Licenses["sources"]:
		Pathname = os.path.join(RootPath, Source["file"])
		try:
			with open(Pathname, encoding="utf-8") as File:
				Text = File.read().strip("\n")
		except (OSError, ValueError) as Error:
			sys.exit("error: could not read license file '%s': %s" % (Pathname, Error))
		Title = Source.get("title")
		Sections.append(Text if Title is None else "# %s\n\n```text\n%s\n```" % (Title, Text))
	return Licenses["name"], "\n\n".join(Sections) + "\n"

def CollectAddonArchives(AddonDirectories, LooseFiles, Excludes):
	Files, _ = ListDataFiles(Excludes)

	LooseDataNames = {Name for Name, _, InData in LooseFiles if InData}
	Archives = {PkName: []}
	for Name, Pathname in Files:
		if Name in LooseDataNames:
			continue
		Addon = next((Addon for Directory, Addon in AddonDirectories.items() if Name.startswith(Directory + "/")), None)
		Archive = PkName if Addon is None else AddonPath + Addon + ".pk"
		Archives.setdefault(Archive, []).append((Name, Pathname))
	return Archives

def ReadPkCrcs(Pathname):
	if not os.path.isfile(Pathname):
		return None
	with zipfile.ZipFile(Pathname) as Archive:
		return {Info.filename: Info.CRC for Info in Archive.infolist() if not Info.is_dir()}

def ReadPackageCrcs(OutPath):
	# Read the file CRCs for each pack in the package directory.
	Names = [PkName]
	AddonsPath = os.path.join(OutPath, AddonPath)
	if os.path.isdir(AddonsPath):
		Names += sorted(AddonPath + Entry for Entry in os.listdir(AddonsPath) if Entry.endswith(".pk"))
	Packs = {}
	for Name in Names:
		Crcs = ReadPkCrcs(os.path.join(OutPath, Name))
		if Crcs is not None:
			Packs[Name] = Crcs
	return Packs

def WritePk(Pathname, Files):
	# Fixed timestamps and sorted entries keep the archive byte-identical between runs.
	TempPathname = Pathname + ".tmp"
	with zipfile.ZipFile(TempPathname, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as Archive:
		for Name, SourcePathname in Files:
			Info = zipfile.ZipInfo(Name, date_time=(1980, 1, 1, 0, 0, 0))
			Info.compress_type = zipfile.ZIP_DEFLATED
			Info.external_attr = 0o644 << 16
			with open(SourcePathname, "rb") as File:
				Archive.writestr(Info, File.read(), zipfile.ZIP_DEFLATED, 9)
	os.replace(TempPathname, Pathname)

def WriteZip(Pathname, Directory, Licenses):
	LicensesName, LicensesText = Licenses
	Files = []
	for Parent, _, Names in os.walk(Directory):
		for Name in Names:
			SourcePathname = os.path.join(Parent, Name)
			Files.append((os.path.relpath(SourcePathname, Directory).replace(os.sep, "/"), SourcePathname))
	with zipfile.ZipFile(Pathname, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as Archive:
		for Name, SourcePathname in sorted(Files):
			Archive.write(SourcePathname, Name)
		# The app bundle on macOS has the licenses inside
		if not IsMac:
			Info = zipfile.ZipInfo(LicensesName, date_time=datetime.datetime.now().timetuple()[:6])
			Info.external_attr = 0o644 << 16
			Archive.writestr(Info, LicensesText.encode("utf-8"), zipfile.ZIP_DEFLATED, 9)

def PrintPkDiff(ArchiveName, OldCrcs, NewCrcs):
	if OldCrcs is None:
		print("No previous %s to compare with" % ArchiveName)
		return
	Added = sorted(set(NewCrcs) - set(OldCrcs))
	Removed = sorted(set(OldCrcs) - set(NewCrcs))
	Changed = sorted(Name for Name in set(NewCrcs) & set(OldCrcs) if NewCrcs[Name] != OldCrcs[Name])
	if not Added and not Removed and not Changed:
		print("%s content is unchanged" % ArchiveName)
		return
	print("Compared to the previous %s:" % ArchiveName)
	for Label, Names in (("added", Added), ("removed", Removed), ("changed", Changed)):
		for Entry in Names:
			print("  %-8s%s" % (Label, Entry))

def ValidateOutputPaths(Directories, ZipPaths):
	ResolvedPaths = []
	for Pathname in Directories + ZipPaths:
		IsZip = Pathname in ZipPaths
		IsExpectedType = os.path.isfile(Pathname) if IsZip else os.path.isdir(Pathname)
		if os.path.lexists(Pathname) and (os.path.islink(Pathname) or not IsExpectedType):
			sys.exit("error: package destination '%s' must be a %s" % (Pathname, "file" if IsZip else "directory"))
		Resolved = os.path.normcase(os.path.realpath(Pathname)).rstrip(os.sep) + os.sep
		if any(Resolved.startswith(Other) or Other.startswith(Resolved) for Other in ResolvedPaths):
			sys.exit("error: package destinations must be different and must not contain one another")
		ResolvedPaths.append(Resolved)

def ValidateReplacedPackage(Pathname, Executable):
	# Publishing deletes the contents of the destination, so it must be empty or a package
	if os.path.isdir(Pathname) and os.listdir(Pathname) and not os.path.isfile(os.path.join(Pathname, Executable)):
		sys.exit("error: package destination '%s' is not empty and has no '%s', so it is not replaced" % (Pathname, Executable))

def StagePackage(Destination, Stack):
	# Stage beside the destination so publishing can use a directory rename.
	Parent = os.path.dirname(Destination)
	os.makedirs(Parent, exist_ok=True)
	Staging = Stack.enter_context(tempfile.TemporaryDirectory(prefix=".aamp-package-", dir=Parent))
	Package = os.path.join(Staging, "package")
	os.mkdir(Package)
	return Package

def PublishPackages(Packages):
	Replaced = []
	try:
		for Destination, Package in Packages:
			Previous = Package + ".previous"
			if os.path.exists(Destination):
				os.replace(Destination, Previous)
			Replaced.append((Destination, Package, Previous))
			os.replace(Package, Destination)
	except OSError:
		for Destination, Package, Previous in reversed(Replaced):
			if os.path.exists(Destination):
				os.replace(Destination, Package)
			if os.path.exists(Previous):
				os.replace(Previous, Destination)
		raise

def Main():
	OpenLog()
	Version = ReadVersion()
	PackageSuffix = Version + "-" + GetPlatformName()
	DefaultDirectory = ".workspace/package/aamp-" + PackageSuffix
	DefaultCliDirectory = ".workspace/package/aamp-cli-" + PackageSuffix
	Parser = argparse.ArgumentParser(description="Build aamp and aamp-cli in release for default and except on macOS legacy CPUs (SSE4), package each aamp build with data and add-on packs and the loose files of the manifest as a directory and a zip file with the licenses and each aamp-cli build on its own as a directory")
	Parser.add_argument("--out", default=os.path.join(RootPath, DefaultDirectory), help="destination directory of the default aamp build, the legacy CPU build adds -legacy-cpu (default: " + DefaultDirectory + ")")
	Parser.add_argument("--cli-out", default=os.path.join(RootPath, DefaultCliDirectory), help="destination directory of the default aamp-cli build, the legacy CPU build adds -legacy-cpu (default: " + DefaultCliDirectory + ")")
	Parser.add_argument("--target", help="target passed to bam (uses bam's default if omitted)")
	Parser.add_argument("-f", "--force", action="store_true", help="rebuild all files of each aamp and aamp-cli build")
	Arguments = Parser.parse_args()

	if HostSystem in ("FreeBSD", "Linux") and not IsX64:
		sys.exit("error: FreeBSD and Linux packaging requires an x86-64 host")

	Target = Arguments.target
	print("Target: %s" % ("bam default" if Target is None else Target))

	AddonDirectories, LooseFiles, Excludes, Licenses = ReadManifest()
	if IsMac:
		# Users only see one file on macOS, so the add-ons go in the main pack
		AddonDirectories = {}
	OutPaths = [os.path.abspath(Arguments.out) + Suffix for Suffix, _ in Variants]
	CliOutPaths = [os.path.abspath(Arguments.cli_out) + Suffix for Suffix, _ in Variants]
	ZipPaths = {Pathname: Pathname + ".zip" for Pathname in OutPaths}
	ValidateOutputPaths(OutPaths + CliOutPaths, list(ZipPaths.values()))
	for OutPath, CliOutPath in zip(OutPaths, CliOutPaths):
		ValidateReplacedPackage(OutPath, GuiExecutablePath)
		ValidateReplacedPackage(CliOutPath, CliExecutable)
	OldPacks = {OutPath: ReadPackageCrcs(os.path.join(OutPath, GuiDataPath)) for OutPath in OutPaths}

	with ExitStack() as Stack:
		Staged = {Pathname: StagePackage(Pathname, Stack) for Pathname in OutPaths + CliOutPaths}
		for OutPath, CliOutPath, (_, Options) in zip(OutPaths, CliOutPaths, Variants):
			print("")
			print("Building %s and %s" % (OutPath, CliOutPath))
			BuildExecutables(Target, Staged[OutPath], Staged[CliOutPath], Options, Arguments.force)
		BuildShaders(Target, os.path.join(os.path.dirname(Staged[OutPaths[0]]), "tools"))

		Archives = CollectAddonArchives(AddonDirectories, LooseFiles, Excludes)
		for OutPath in OutPaths:
			WriteGuiPackage(OutPath, Staged[OutPath], LooseFiles, Archives, OldPacks[OutPath])
			if IsMac:
				WriteBundle(os.path.join(Staged[OutPath], BundlePath), Version, Licenses)
		StagedZips = {}
		for OutPath, ZipPath in ZipPaths.items():
			StagedZips[ZipPath] = Staged[OutPath] + ".zip"
			WriteZip(StagedZips[ZipPath], Staged[OutPath], Licenses)
		PublishPackages(list(Staged.items()) + list(StagedZips.items()))

	for CliOutPath in CliOutPaths:
		print("")
		print("Packaged %s" % CliOutPath)
		print("  %-24s%10d bytes" % (CliExecutable, os.path.getsize(os.path.join(CliOutPath, CliExecutable))))

	print("")
	for ZipPath in ZipPaths.values():
		print("Zipped %s  %d bytes" % (ZipPath, os.path.getsize(ZipPath)))

def BuildExecutables(Target, GuiPackage, CliPackage, Options, Force):
	# Both variants share bam's build directory. Copy each build before starting the next.
	BuildArguments = ["config=release", "unit=cli,gui", "postcopy=" + GuiPackage] + Options
	if Force:
		BuildArguments.insert(0, "-f")
	Run(GetBamCommand(Target) + BuildArguments + GetBamFlags())
	for Executable in (GuiExecutable, CliExecutable):
		if not os.path.isfile(os.path.join(GuiPackage, Executable)):
			sys.exit("error: bam did not produce '%s' in '%s'" % (Executable, GuiPackage))
	shutil.move(os.path.join(GuiPackage, CliExecutable), os.path.join(CliPackage, CliExecutable))
	if IsMac:
		os.makedirs(os.path.join(GuiPackage, os.path.dirname(GuiExecutablePath)))
		shutil.move(os.path.join(GuiPackage, GuiExecutable), os.path.join(GuiPackage, GuiExecutablePath))

def WriteGuiPackage(OutPath, Package, LooseFiles, Archives, OldPacks):
	print("")
	print("Packaging to %s" % OutPath)
	print("  %-24s%10d bytes" % (GuiExecutable, os.path.getsize(os.path.join(Package, GuiExecutablePath))))
	for Name, SourcePathname, _ in LooseFiles:
		Pathname = os.path.join(Package, GuiDataPath, Name)
		os.makedirs(os.path.dirname(Pathname), exist_ok=True)
		shutil.copyfile(SourcePathname, Pathname)
		print("  %-24s%10d bytes" % (Name, os.path.getsize(Pathname)))
	for Name, Files in Archives.items():
		PkPathname = os.path.join(Package, GuiDataPath, Name)
		os.makedirs(os.path.dirname(PkPathname), exist_ok=True)
		WritePk(PkPathname, Files)
		print("  %-24s%10d bytes  (%d files)" % (Name, os.path.getsize(PkPathname), len(Files)))
		PrintPkDiff(Name, OldPacks.get(Name), ReadPkCrcs(PkPathname))
	for Name in sorted(set(OldPacks) - set(Archives)):
		print("  %-24sremoved" % Name)

def ReadIco(Pathname):
	# Map the size of each image in the icon to the PNG data
	with open(Pathname, "rb") as File:
		Data = File.read()
	Images = {}
	for Index in range(struct.unpack_from("<H", Data, 4)[0]):
		Size, Length, Offset = struct.unpack_from("<B7xII", Data, 6 + 16 * Index)
		# ICO stores a size of 256 as 0
		Images[Size or 256] = Data[Offset:Offset + Length]
	return Images

def WriteBundle(Bundle, Version, Licenses):
	LicensesName, LicensesText = Licenses
	with open(os.path.join(Bundle, "Contents", "Resources", LicensesName), "w", encoding="utf-8") as File:
		File.write(LicensesText)

	# An ICNS file can hold the PNG images of the ICO file as they are
	Images = ReadIco(os.path.join(DataPath, "app", "icon.ico"))
	Icon = b""
	for Type, Size in ((b"ic11", 32), (b"ic12", 64), (b"ic07", 128), (b"ic08", 256), (b"ic13", 256)):
		Icon += Type + struct.pack(">I", 8 + len(Images[Size])) + Images[Size]
	with open(os.path.join(Bundle, "Contents", "Resources", "icon.icns"), "wb") as File:
		File.write(b"icns" + struct.pack(">I", 8 + len(Icon)) + Icon)

	Info = {
		"CFBundleExecutable": GuiExecutable,
		"CFBundleIconFile": "icon.icns",
		"CFBundleIdentifier": "io.github.mburetorp.aamp",
		"CFBundleName": "aamp",
		"CFBundlePackageType": "APPL",
		"CFBundleShortVersionString": Version[1:],
		"CFBundleVersion": Version[1:],
		"NSHighResolutionCapable": True,
	}
	with open(os.path.join(Bundle, "Contents", "Info.plist"), "wb") as File:
		plistlib.dump(Info, File)

	# Ad-hoc signature, which seals the files of the bundle but does not name a developer
	Run(["codesign", "--force", "--sign", "-", Bundle])

Main()
