Unit:Using("../SPIRV-Cross")
Unit:Using("../SDL3")

function Unit:IncludeInTarget(target)
	return family == "windows" or platform == "macosx"
end

function Unit:Patch(settings, target, config)
	self:DefaultPatch(settings, target, config)

	settings.cc.includes:Add(PathJoin(self.path, "include"))
	settings.cc.defines:Add("F_WITH_SDL_SHADERCROSS=1")

	if family == "windows" then
		settings.link.libs:Add("dxcompiler")
	end
end

function Unit:PatchLocal(settings, target, config)
	self:DefaultPatchLocal(settings, target, config)

	settings.cc.includes:Add(PathJoin(self.path, "../SPIRV-Cross/src"))

	if family == "windows" then
		settings.cc.defines:Add("SDL_SHADERCROSS_DXC=1")
	end

	SettingsUtil.DisableWarnings(settings)
end

function Unit:Build(settings)
	local obj = Compile(settings, Collect(PathJoin(self.path, "src/*.c")))
	local bin = StaticLibrary(settings, self.path, obj)
end
