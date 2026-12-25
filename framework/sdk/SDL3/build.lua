function Unit:CheckPrerequisites(checks)
	checks:AddPkgConfig("sdl3")
end

function Unit:Init()
	self:DefaultInit()

	self.static_library = false
end

function Unit:Patch(settings, target, config)
	self:DefaultPatch(settings, target, config)

	if family == "windows" then
		settings.link.libpath:Add(PathJoin(self.path, "lib"))
		settings.cc.includes:Add(PathJoin(self.path, "include"))
		settings.link.libs:Add("SDL3-static")

		-- SDL3 static library dependencies
		settings.link.libs:Add("kernel32")
		settings.link.libs:Add("user32")
		settings.link.libs:Add("gdi32")
		settings.link.libs:Add("winmm")
		settings.link.libs:Add("imm32")
		settings.link.libs:Add("ole32")
		settings.link.libs:Add("oleaut32")
		settings.link.libs:Add("version")
		settings.link.libs:Add("uuid")
		settings.link.libs:Add("advapi32")
		settings.link.libs:Add("setupapi")
		settings.link.libs:Add("shell32")
		settings.link.libs:Add("hid")
		settings.link.libs:Add("dinput8")
	elseif platform == "freebsd" then
		settings.cc.includes:Add("/usr/local/include/SDL3")
		settings.link.libs:Add("SDL3")
	elseif platform == "linux" then
		settings.cc.includes:Add("/usr/include/SDL3")
		settings.link.libs:Add("SDL3")
	elseif platform == "macosx" then
		BuildSystem:LinkPkgConfig(settings, "sdl3")
	end

	settings.cc.defines:Add("F_WITH_SDL3=1")
end
