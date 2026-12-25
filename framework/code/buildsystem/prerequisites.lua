local supports_pkg_config = family == "unix"

-- -----------------------------------------------------------------
-- Function:	ReportFailedCheck
-- Description: N/A
-- -----------------------------------------------------------------
local function ReportFailedCheck(check_type, name, message)
	error("buildsystem: failed " .. check_type .. " check '" .. name .. "': " .. message:gsub("%.$", ""), 0)
end

-- -----------------------------------------------------------------
-- Function:	CheckPackageFiles
-- Description: Check files relative to a pkg-config directory
-- -----------------------------------------------------------------
local function CheckPackageFiles(tool, package, variable, files)
	if not next(files) then
		return
	end

	local command = assert(io.popen(tool .. " --variable=" .. variable .. " " .. package))
	local directory = command:read("*l")

	if not command:close() or not directory or directory == "" then
		ReportFailedCheck("pkg-config", package, "Could not read " .. variable)
	end

	for filename in pairs(files) do
		local path = PathJoin(directory, filename)
		if not os.execute("test -f " .. ToShellQuotedString(path)) then
			ReportFailedCheck("pkg-config", package, "Missing '" .. path .. "' (install development package)")
		end
	end
end

-- -----------------------------------------------------------------
-- Function:	CheckPackages
-- Description: Check package metadata for selected units
-- -----------------------------------------------------------------
local function CheckPackages(packages)
	if not supports_pkg_config then
		return
	end

	local tool = BuildSystem:GetPkgConfigTool()
	local names = table.keys(packages)
	for _,package in ipairs(names) do
		if not os.execute(tool .. " --print-errors --exists " .. package) then
			ReportFailedCheck("pkg-config", package, "Install missing development packages or set PKG_CONFIG_PATH")
		end

		local files = packages[package]

		CheckPackageFiles(tool, package, "includedir", files.headers)
		CheckPackageFiles(tool, package, "libdir", files.libraries)

		print("buildsystem: passed pkg-config check '" .. package .. "'")
	end
end

-- -----------------------------------------------------------------
-- Function:	CheckEnvVariables
-- Description: N/A
-- -----------------------------------------------------------------
local function CheckEnvVariables(env_variables)
	local env_variable_names = table.keys(env_variables)

	for _,name in ipairs(env_variable_names) do
		local value = os.getenv(name)
		if not value or value == "" then
			ReportFailedCheck("env variable", name, env_variables[name])
		end

		print("buildsystem: passed env variable check '" .. name .. "'")
	end
end

-- -----------------------------------------------------------------
-- Function:	CollectPrerequisites
-- Description: N/A
-- -----------------------------------------------------------------
local function CollectPrerequisites(check_units)
	local packages = {}
	local env_variables = {}
	local checks = {}

	function checks:AddPkgConfig(package, header, library)
		if not supports_pkg_config then
			return
		end

		assert(package:match("^[%w][%w_.+%-]*$"), "invalid pkg-config module name")
		local files = packages[package] or { headers = {}, libraries = {} }
		packages[package] = files
		if header then
			files.headers[header] = true
		end
		if library then
			files.libraries[library] = true
		end
	end

	function checks:AddEnvVariable(name, message)
		env_variables[name] = message or env_variables[name] or "Variable is unset or empty"
	end

	-- Collect checks
	local check_paths = table.keys(check_units)
	for _,path in ipairs(check_paths) do
		check_units[path]:CheckPrerequisites(checks)
	end

	return packages, env_variables
end

-- -----------------------------------------------------------------
-- Function:	GetCheckUnits
-- Description: N/A
-- -----------------------------------------------------------------
local function GetCheckUnits()
	local targets = BuildSystem:GetTargetsToBuild()
	local units = BuildSystem:GetUnitsToBuild()
	if #targets == 0 or #units == 0 then
		error("buildsystem: check=1 requires a valid target and unit selection", 0)
	end

	local check_units = {}
	local function Collect(unit)
		if unit.CheckPrerequisites then
			check_units[unit.path] = unit
		end
	end

	for _,target_name in ipairs(targets) do
		local target = BuildSystem.targets[target_name]
		for _,path in ipairs(units) do
			local unit = BuildSystem.units[path]
			if unit:IncludeInTarget(target) then
				Collect(unit)
				for _,dep_path in ipairs(BuildSystem:BuildDependencyArray(unit, target)) do
					Collect(BuildSystem.units[dep_path])
				end
			end
		end
	end

	return check_units
end

-- -----------------------------------------------------------------
-- Function:	CheckPrerequisites
-- Description: Check external dependencies
-- -----------------------------------------------------------------
function BuildSystem:CheckPrerequisites()
	local check_units = GetCheckUnits()
	local packages, env_variables = CollectPrerequisites(check_units)

	-- Check installed packages
	if next(packages) then
		CheckPackages(packages)
	end

	-- Check environment variables
	CheckEnvVariables(env_variables)

	if not next(packages) and not next(env_variables) then
		print("buildsystem: no prerequisites checks for selected units")
	else
		print("buildsystem: all prerequisite checks passed")
	end
end