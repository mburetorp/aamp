Unit:Using("../../graphics/gpu")
Unit:Using("../../../../sdk/SDL3")
Unit:Using("../../../../sdk/glad")

function Unit:CheckPrerequisites(checks)
	if platform ~= "macosx" then
		checks:AddPkgConfig("gl")
	end
end

function Unit:Patch(settings, target, config)
	self:DefaultPatch(settings, target, config)

	if family == "windows" then
		settings.link.libs:Add("opengl32")
	elseif platform == "macosx" then
		settings.link.flags:Add("-framework OpenGL")
	elseif family == "unix" then
		settings.link.libs:Add("GL")
	end

	settings.cc.defines:Add("F_WITH_GPUDRV_OPENGL=1")
end