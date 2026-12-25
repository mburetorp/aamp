Import("code/buildsystem/buildsystem.lua")

-- ----------------------------------------------------------------
-- Add targets
-- ----------------------------------------------------------------
if family == "windows" then
	BuildSystem:AddTarget("win", "code/buildsystem/target/target_windows.lua", "", true)
	BuildSystem:AddTarget("win-clang", "code/buildsystem/target/target_windows.lua", "compiler:clang-cl", false)
elseif platform == "macosx" then
	BuildSystem:AddTarget("mac", "code/buildsystem/target/target_mac.lua", "", true)
elseif family == "unix" then
	BuildSystem:AddTarget("nix", "code/buildsystem/target/target_nix.lua", "", true)
else
	error("unsupported operating system '" .. family .. "'")
end

-- ----------------------------------------------------------------
-- Add configs
-- ----------------------------------------------------------------
BuildSystem:AddConfig("debug", "code/buildsystem/config/config_debug.lua")
BuildSystem:AddConfig("debug-analyze", "code/buildsystem/config/config_debug_analyze.lua")
BuildSystem:AddConfig("debug-optimized", "code/buildsystem/config/config_debug_optimized.lua")
BuildSystem:AddConfig("sanitize", "code/buildsystem/config/config_sanitize.lua")

if family == "unix" then
--	BuildSystem:AddConfig("sanitize-memory", "code/buildsystem/config/config_sanitize_memory.lua")
	BuildSystem:AddConfig("sanitize-thread", "code/buildsystem/config/config_sanitize_thread.lua")
end

BuildSystem:AddConfig("optimized", "code/buildsystem/config/config_optimized.lua")
BuildSystem:AddConfig("release", "code/buildsystem/config/config_release.lua")
--BuildSystem:AddConfig("profile", "code/buildsystem/config/config_profile.lua")

-- ----------------------------------------------------------------
-- Add projects
-- ----------------------------------------------------------------
local unit_testbuild = BuildSystem:AddUnit("code/tests/testbuild")
local unit_telnet = BuildSystem:AddUnit("code/tests/telnet")
local unit_shadercompiler = BuildSystem:AddUnit("code/tests/shadercompiler")
local unit_testbed = BuildSystem:AddUnit("code/tests/testbed")
local unit_unittest = BuildSystem:AddUnit("code/tests/unittest")

BuildSystem:AddProject("framework/buildsystem", "code/buildsystem", {}, nil, false)
BuildSystem:AddProject("framework/framework", "code/framework", { "AGENTS.md" }, nil, false)
BuildSystem:AddProject("framework/sdk", "sdk", {}, nil, false)
BuildSystem:AddProject("framework/tests/testbuild", "code/tests/testbuild", {}, unit_testbuild, false)
BuildSystem:AddProject("framework/tests/telnet", "code/tests/telnet", {}, unit_telnet, false)
BuildSystem:AddProject("framework/tests/shadercompiler", "code/tests/shadercompiler", {}, unit_shadercompiler, false)
BuildSystem:AddProject("framework/tests/testbed","code/tests/testbed", {}, unit_testbed, false)
BuildSystem:AddProject("framework/tests/unittest", "code/tests/unittest", {}, unit_unittest, false)
