Unit:Using("../../graphics/gpu")
Unit:Using("../../../../sdk/SDL3")

function Unit:IncludeInTarget(target)
	return platform ~= "macosx"
end

function Unit:CheckPrerequisites(checks)
	if family == "windows" then
		checks:AddEnvVariable("VULKAN_SDK", "Vulkan SDK is not installed")
	else
		checks:AddPkgConfig("vulkan", "vulkan/vulkan.h", "libvulkan.so")
	end
end

function Unit:Patch(settings, target, config)
	self:DefaultPatch(settings, target, config)

	if family == "windows" then
		local vulkan_sdk = PathUtil.ToPOSIX(os.getenv("VULKAN_SDK"))
		settings.cc.includes:Add(vulkan_sdk .. "/Include")
		settings.link.libpath:Add(vulkan_sdk .. "/Lib")
		settings.link.libs:Add("vulkan-1")
		settings.link.flags:Add("/DEFAULTLIB:delayimp")
		settings.link.flags:Add("/DELAYLOAD:vulkan-1.dll")			-- delay load Vulkan DLL
		settings.link.flags:Add("/IGNORE:4199")						-- ignore warning because of delay load
	elseif family == "unix" then
		settings.link.libs:Add("vulkan")
	end

	settings.cc.defines:Add("F_WITH_GPUDRV_VULKAN=1")
end
