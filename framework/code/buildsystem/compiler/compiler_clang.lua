-- -----------------------------------------------------------------
-- Function:	CustomDriverClang_Link
-- Description: N/A
-- -----------------------------------------------------------------
local function CustomDriverClang_Link(label, output, inputs, settings)
	local use_group = platform == "linux" -- GNU ld needs a group to resolve circular dependencies
	local e = settings.link.exe .. " -o " .. output
	local e = e .. " " .. settings.link.inputflags
	local e = e .. (use_group and " -Wl,--start-group " or " ")
	local e = e .. TableToString(inputs, '', ' ')
	local e = e .. TableToString(settings.link.extrafiles, '', ' ')
	local e = e .. (use_group and " -Wl,--end-group " or "")
	local e = e .. TableToString(settings.link.libpath, '-L', ' ')
	local e = e .. TableToString(settings.link.libs, '-l', ' ')
	local e = e .. TableToString(settings.link.frameworkpath, '-F', ' ')
	local e = e .. TableToString(settings.link.frameworks, '-framework ', ' ')
	local e = e .. settings.link.flags:ToString()
	local e = e .. settings.cc.flags:ToString() -- jmb: Compiler and linker flags should match when using LTO
	AddJob(output, label, e)
end

-- -----------------------------------------------------------------
-- Function:	SetCompilerClang
-- Description: N/A
-- -----------------------------------------------------------------
function SetCompilerClang(settings)
	SetDriversClang(settings)
	settings.link.Driver = CustomDriverClang_Link
	settings.cc.defines:Add("F_COMPILER_CLANG=1")
	settings.compiler = "clang"
end
