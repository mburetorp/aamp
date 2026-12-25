ImportTarget("toolchain_mac.lua")

Target:AddDriver("../../framework/consoleapp", "../../framework/driver/base_std", { group = "base", key = "std", priority = 10 })
Target:AddDriver("../../framework/consoleapp", "../../framework/driver/consoleapp_posix")

Target:AddDriver("../../framework/app", "../../framework/driver/base_sdl", { group = "base", key = "sdl", priority = 20 })
Target:AddDriver("../../framework/app", "../../framework/driver/app_sdl")
Target:AddDriver("../../framework/app", "../../framework/driver/app_posix")

Target:AddDriver("../../framework/graphics/gpu", "../../framework/driver/gpu_sdl")

-- -----------------------------------------------------------------
-- Function:	Target:Execute
-- Description: N/A
-- -----------------------------------------------------------------
function Target:Execute()
end
