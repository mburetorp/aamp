local cached_tool = nil
local cached_packages = {}

-- -----------------------------------------------------------------
-- Function:	ReadPkgConfigInfo
-- Description: Read include paths and linker flags
-- -----------------------------------------------------------------
local function ReadPkgConfigInfo(package)
	local command = assert(io.popen(BuildSystem:GetPkgConfigTool() .. " --print-errors --cflags-only-I --libs " .. package))
	local output = command:read("*l") or ""

	if not command:close() and not ScriptArgs["workspace"] then
		error("buildsystem: pkg-config package '" .. package .. "' not found: Install missing development packages or set PKG_CONFIG_PATH", 0)
	end

	local includes = {}
	local link = {}
	for flag in output:gmatch("%S+") do
		if flag:sub(1, 2) == "-I" then
			table.insert(includes, flag:sub(3))
		else
			table.insert(link, flag)
		end
	end

	return { includes = includes, link = table.concat(link, " ") }
end

-- -----------------------------------------------------------------
-- Function:	GetPkgConfigTool
-- Description: Find an installed tool that can read pkg-config metadata
-- -----------------------------------------------------------------
function BuildSystem:GetPkgConfigTool()
	assert(family == "unix")

	if cached_tool then
		return cached_tool
	end

	for _,tool in ipairs({ "pkg-config", "pkgconf" }) do
		if os.execute("command -v " .. tool .. " >/dev/null 2>&1") then
			cached_tool = tool
			return cached_tool
		end
	end

	error("buildsystem: pkg-config not found: Install pkg-config or pkgconf", 0)
end

-- -----------------------------------------------------------------
-- Function:	LinkPkgConfig
-- Description: Add include paths and linker flags to settings
-- -----------------------------------------------------------------
function BuildSystem:LinkPkgConfig(settings, package)
	local info = cached_packages[package] or ReadPkgConfigInfo(package)
	cached_packages[package] = info

	for _,path in ipairs(info.includes) do
		settings.cc.includes:Add(path)
	end

	settings.link.flags:Add(info.link)
end
