local build_freetype = family == "windows"

function Unit:CheckPrerequisites(checks)
	checks:AddPkgConfig("freetype2")
end

function Unit:Patch(settings, target, config)
	if build_freetype then
		self:DefaultPatch(settings, target, config)
		settings.cc.includes:Add(PathJoin(self.path, "include"))
	elseif platform == "freebsd" then
		settings.cc.includes:Add("/usr/local/include/freetype2")
		settings.link.libs:Add("freetype")
	elseif platform == "linux" then
		settings.cc.includes:Add("/usr/include/freetype2")
		settings.link.libs:Add("freetype")
	elseif platform == "macosx" then
		BuildSystem:LinkPkgConfig(settings, "freetype2")
	end
end

function Unit:PatchLocal(settings, target, config)
	self:DefaultPatchLocal(settings, target, config)

	if build_freetype then
		settings.cc.defines:Add("FT2_BUILD_LIBRARY")
		SettingsUtil.DisableWarnings(settings)
	end
end

function Unit:Build(settings)
	if build_freetype then
		local src = Collect(
			PathJoin(self.path, "src/autofit/autofit.c"),
			PathJoin(self.path, "src/base/ftbase.c"),
			PathJoin(self.path, "src/base/ftbbox.c"),
			PathJoin(self.path, "src/base/ftbdf.c"),
			PathJoin(self.path, "src/base/ftbitmap.c"),
			PathJoin(self.path, "src/base/ftcid.c"),
			PathJoin(self.path, "src/base/ftfstype.c"),
			PathJoin(self.path, "src/base/ftgasp.c"),
			PathJoin(self.path, "src/base/ftglyph.c"),
			PathJoin(self.path, "src/base/ftgxval.c"),
			PathJoin(self.path, "src/base/ftinit.c"),
			PathJoin(self.path, "src/base/ftmm.c"),
			PathJoin(self.path, "src/base/ftotval.c"),
			PathJoin(self.path, "src/base/ftpatent.c"),
			PathJoin(self.path, "src/base/ftpfr.c"),
			PathJoin(self.path, "src/base/ftstroke.c"),
			PathJoin(self.path, "src/base/ftsynth.c"),
			PathJoin(self.path, "src/base/fttype1.c"),
			PathJoin(self.path, "src/base/ftwinfnt.c"),
			PathJoin(self.path, "src/bdf/bdf.c"),
			PathJoin(self.path, "src/bzip2/ftbzip2.c"),
			PathJoin(self.path, "src/cache/ftcache.c"),
			PathJoin(self.path, "src/cff/cff.c"),
			PathJoin(self.path, "src/cid/type1cid.c"),
			PathJoin(self.path, "src/gzip/ftgzip.c"),
			PathJoin(self.path, "src/lzw/ftlzw.c"),
			PathJoin(self.path, "src/pcf/pcf.c"),
			PathJoin(self.path, "src/pfr/pfr.c"),
			PathJoin(self.path, "src/psaux/psaux.c"),
			PathJoin(self.path, "src/pshinter/pshinter.c"),
			PathJoin(self.path, "src/psnames/psmodule.c"),
			PathJoin(self.path, "src/raster/raster.c"),
			PathJoin(self.path, "src/sdf/sdf.c"),
			PathJoin(self.path, "src/sfnt/sfnt.c"),
			PathJoin(self.path, "src/smooth/smooth.c"),
			PathJoin(self.path, "src/svg/svg.c"),
			PathJoin(self.path, "src/truetype/truetype.c"),
			PathJoin(self.path, "src/type1/type1.c"),
			PathJoin(self.path, "src/type42/type42.c"),
			PathJoin(self.path, "src/winfonts/winfnt.c"),
			PathJoin(self.path, "builds/windows/ftdebug.c"),
			PathJoin(self.path, "builds/windows/ftsystem.c")
		)

		local obj = Compile(settings, src)
		local bin = StaticLibrary(settings, self.path, obj)
	end
end
