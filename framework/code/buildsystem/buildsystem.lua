-- Import utils
Import("util/util.lua")
Import("util/path.lua")
Import("util/settings.lua")
Import("util/textwriter.lua")
Import("util/language_ext.lua")

-- Declare build system
BuildSystem = {
	framework_root = PathJoin(PathUtil.GetScriptPath(), "../.."),		-- Framework root path
	units = {},														-- Unit table
	unit_stack = {},												-- Unit stack array to keep track of the current unit in recursive adds
	targets = {},													-- Target table
	target_names = {},												-- Target name array to preserve order
	configs = {},													-- Config table
	config_names = {},												-- Config name array to preserve order
	projects = {},													-- Project array
	workspaces = {},												-- Workspace table
	workspace_name = "",											-- Generated workspace name, if not set, use default project name
	options = {},													-- Available build options table
	enabled_options = {},											-- Enabled build options table
	use_hash_intermediate_path = false,								-- Use hash for intermediate path instead of subdirectories
	dep_array_cache = {}											-- Cache for BuildDependencyArray
}

-- Import subsystems
Import("unit.lua")
Import("config.lua")
Import("target.lua")
Import("pkgconfig.lua")
Import("prerequisites.lua")

-- Import compilers
Import("compiler/compiler_cl.lua")
Import("compiler/compiler_gcc.lua")
Import("compiler/compiler_clang.lua")

-- -----------------------------------------------------------------
-- Function:	MakeIntermediateOutput
-- Description: N/A
-- -----------------------------------------------------------------
local function MakeIntermediateOutput(path)
	if BuildSystem.use_hash_intermediate_path then
		-- No directories in output path
		return PathBase(PathFilename(path)) .. "_" .. PathHash(PathDir(path))
	else
		local any_removed

		-- Strip file extension
		path = PathBase(path)
		-- Strip module path prefix
		path, any_removed = path:strip_common_prefix(PathUtil.GetScriptPath())
		-- Strip root and parent directory prefixes
		path, any_removed = path:strip_common_prefix("/")
		repeat
			path, any_removed = path:strip_common_prefix("../")
		until not any_removed

		return path
	end
end

-- -----------------------------------------------------------------
-- Function:	IntermediateOutputObj
-- Description: N/A
-- -----------------------------------------------------------------
local function IntermediateOutputObj(target, config)
	return function(settings, input)
		return PathJoin(PathJoin(config.output_directory, "obj"), MakeIntermediateOutput(input))
	end
end

-- -----------------------------------------------------------------
-- Function:	IntermediateOutputLib
-- Description: N/A
-- -----------------------------------------------------------------
local function IntermediateOutputLib(target, config)
	return function(settings, input)
		return PathJoin(PathJoin(config.output_directory, "lib"), MakeIntermediateOutput(input))
	end
end

-- -----------------------------------------------------------------
-- Function:	IntermediateOutputExe
-- Description: N/A
-- -----------------------------------------------------------------
local function IntermediateOutputExe(target, config)
	return function(settings, input)
		return PathJoin(PathJoin(config.output_directory, "exe"), PathBase(PathFilename(input)) .. settings.config_ext)
	end
end

-- -----------------------------------------------------------------
-- Function:	AddOption
-- Description: Options can be used by targets and configs for anything
-- -----------------------------------------------------------------
function BuildSystem:AddOption(name)
	self.options[name] = true
end

-- -----------------------------------------------------------------
-- Function:	HasOption
-- Description: N/A
-- -----------------------------------------------------------------
function BuildSystem:HasOption(name)
	assert(self.options[name] == true, "option '" .. name .. "' does not exist")
	return self.enabled_options[name] == true
end

-- -----------------------------------------------------------------
-- Function:	ParseOptionString
-- Description: N/A
-- -----------------------------------------------------------------
function BuildSystem:ParseOptionString(options)
	if options == nil then
		return {}
	end

	local enabled_options = {}
	for _,v in ipairs(string.split(options, ",")) do
		if not self.options[v] then
			print("buildsystem: error: option '" .. v .. "' does not exist")
			print("buildsystem: to list accepted arguments use info=1")
			return nil
		end

		enabled_options[v] = true
	end

	return enabled_options
end

-- -----------------------------------------------------------------
-- Function:	GetEnabledOptionsString
-- Description: N/A
-- -----------------------------------------------------------------
function BuildSystem:GetEnabledOptionsString()
	return table.concat(table.keys(self.enabled_options), ",")
end

-- -----------------------------------------------------------------
-- Function:	AddUnit
-- Description: N/A
-- -----------------------------------------------------------------
function BuildSystem:AddUnit(path, automatic)
	local full_path = PathJoin(PathUtil.GetScriptPath(), path)
	local unit = NewUnit(full_path, automatic)

	Unit = unit
	table.insert(self.unit_stack, unit)
	Import(PathJoin(path, "build.lua"))
	table.remove(self.unit_stack, #self.unit_stack)
	Unit = self.unit_stack[#self.unit_stack]

	self.units[full_path] = unit

	return unit
end

-- -----------------------------------------------------------------
-- Function:	AddProject
-- Description: Add project for workspace generation (e.g. Visual Studio)
-- Parameters:	name - Name of the project
--				source_path - Path to the source directory
--				user_filters - User file filters, e.g. { "*.cpp", "*.h" }
--				target_unit - Target unit to launch
--				default - If true this project will be the default if only one is supported (VSCode)
-- -----------------------------------------------------------------
function BuildSystem:AddProject(name, source_path, user_filters, target_unit, default)
	if target_unit ~= nil then
		target_unit:Init()
	end

	if default == true then
		assert(target_unit ~= nil, "default project must have a target unit")
		assert(target_unit.executable, "default project must be an executable")
		assert(self:GetDefaultProject() == nil, "only one project can be the default")
	end

	local project = {
		name = name,
		source_path = PathJoin(PathUtil.GetScriptPath(), source_path),
		user_filters = user_filters,
		target_unit = target_unit,
		default = default
	}

	TableLock(project)

	table.insert(self.projects, project)
end

-- -----------------------------------------------------------------
-- Function:	AddWorkspace
-- Description: Add workspace implementation (e.g. Visual Studio)
-- Parameters:	name - Name of the workspace
--				prompt - Prompt to ask the user if they want to generate the workspace
--				generator - Function to generate the workspace
-- -----------------------------------------------------------------
function BuildSystem:AddWorkspace(short_name, long_name, prompt, Generator)
	local workspace = {
		short_name = short_name,
		long_name = long_name,
		prompt = prompt,
		Generator = Generator
	}

	TableLock(workspace)

	assert(self.workspaces[short_name] == nil, "workspace '" .. short_name .. "' already exists")
	self.workspaces[short_name] = workspace
end

-- -----------------------------------------------------------------
-- Function:	SetWorkspaceName
-- Description: Set the generated workspace name, if not set the default
--				project name will be used instead
-- -----------------------------------------------------------------
function BuildSystem:SetWorkspaceName(name)
	self.workspace_name = name
end

-- -----------------------------------------------------------------
-- Function:	GetWorkspaceName
-- Description: Returns the generated workspace name
-- -----------------------------------------------------------------
function BuildSystem:GetWorkspaceName()
	if self.workspace_name ~= "" then
		return self.workspace_name
	else
		local default_project = self:GetDefaultProject()
		if default_project ~= nil then
			return default_project.name
		end
	end
	assert(false, "No workspace name or default project defined")
end

-- -----------------------------------------------------------------
-- Function:	GetWorkspaceSingleProject
-- Description: In editors where a workspace only supports one project
--				at a time (e.g. VSCode or Zed) this function returns
--				the project which should be built and launched. This
--				can be the default project or selected interactively.
-- -----------------------------------------------------------------
function BuildSystem:GetWorkspaceSingleProject()
	if ScriptArgs["workspace.project"] then
		local target_project_arg = ScriptArgs["workspace.project"]

		for _,project in ipairs(self.projects) do
			if project.target_unit and project.name == target_project_arg then
				return project
			end
		end

		print("buildsystem: error: target project '" .. target_project_arg .. "' does not exist")
		return nil
	elseif not GetScriptArgBool("workspace.ask_project", true) then
		-- Let user to select a project to build and launch
		local project_names = {}
		for _,project in ipairs(self.projects) do
			if project.target_unit then
				table.insert(project_names, project.name)
			end
		end

		if #project_names > 1 then
			local project_name = RequestChoice("> Select project to build and launch", project_names)
			for _,project in ipairs(self.projects) do
				if project.name == project_name then
					return project
				end
			end
		end
	end

	return self:GetDefaultProject()
end

-- -----------------------------------------------------------------
-- Function:	GetDefaultProject
-- Description: N/A
-- -----------------------------------------------------------------
function BuildSystem:GetDefaultProject()
	for _,p in ipairs(self.projects) do
		if p.default == true then
			return p
		end
	end
	return nil
end

-- -----------------------------------------------------------------
-- Function:	GetDefaultTarget
-- Description: Returns the target name and target, or nil if not found
-- -----------------------------------------------------------------
function BuildSystem:GetDefaultTarget()
	for k,t in pairs(self.targets) do
		if t.default == true then
			return k,t
		end
	end

	return nil
end

-- -----------------------------------------------------------------
-- Function:	DeoptimizeUnit
-- Description: N/A
-- -----------------------------------------------------------------
function BuildSystem:DeoptimizeUnit(path, config)
	local full_path = PathJoin(PathUtil.GetScriptPath(), path)

	if self.units[full_path] ~= nil then
		self.units[full_path]:Deoptimize(config)
	else
		print("buildsystem: warning: deoptimized unit '" .. path .. "' does not exist")
	end
end

-- -----------------------------------------------------------------
-- Function:	IsTargetDriverPath
-- Description: Returns true if the path is registered as a target driver
-- -----------------------------------------------------------------
local function IsTargetDriverPath(target, path)
	for _,driver_paths in pairs(target.drivers) do
		if table.contains(driver_paths, path) then
			return true
		end
	end
	return false
end

-- -----------------------------------------------------------------
-- Function:	AddDependencyPath
-- Description: Adds a dependency path if it has not already been added
-- -----------------------------------------------------------------
local function AddDependencyPath(deps, dep_set, path)
	if dep_set[path] == nil then
		dep_set[path] = true
		table.insert(deps, path)
	end
end

-- -----------------------------------------------------------------
-- Function:	GetDependencyPaths
-- Description: Returns static and optional target-provided driver dependencies
-- -----------------------------------------------------------------
local function GetDependencyPaths(unit, target, include_target_drivers)
	local deps = {}
	local dep_set = {}

	for _,dep_path in ipairs(unit.dependencies) do
		AddDependencyPath(deps, dep_set, dep_path)
	end

	if include_target_drivers then
		for _,dep_path in ipairs(unit.dependencies) do
			local driver_paths = target.drivers[dep_path]
			if driver_paths ~= nil then
				for _,driver_path in ipairs(driver_paths) do
					AddDependencyPath(deps, dep_set, driver_path)
				end
			end
		end
	end

	return deps
end

-- -----------------------------------------------------------------
-- Function:	BuildDependencyList
-- Description: Builds a list of dependencies for a given unit
-- -----------------------------------------------------------------
function BuildSystem:BuildDependencyArray(unit, target, config, include_target_drivers)
	if include_target_drivers == nil then
		include_target_drivers = true
	end

	if IsTargetDriverPath(target, unit.path) then
		include_target_drivers = false
	end

	-- A nil config means do not filter on configuration, which is what the per target passes want
	local config_key = config and config.name or "*"
	local cache_key = unit.path .. "|" .. target.name .. "|" .. config_key .. "|" .. tostring(include_target_drivers)

	if self.dep_array_cache[cache_key] then
		return self.dep_array_cache[cache_key]
	end

	local list = {}
	local list_set = {}

	for _,dep_path in ipairs(GetDependencyPaths(unit, target, include_target_drivers)) do
		local dep_unit = self.units[dep_path]
		if dep_unit:IncludeInTarget(target) and (config == nil or dep_unit:IncludeInConfig(config)) then
			local subdep_array = BuildSystem:BuildDependencyArray(dep_unit, target, config, include_target_drivers)
			for _,subdep_path in ipairs(subdep_array) do
				if subdep_path ~= unit.path and list_set[subdep_path] == nil then
					list_set[subdep_path] = true
					table.insert(list, subdep_path)
				end
			end
			if dep_path ~= unit.path and list_set[dep_path] == nil then
				list_set[dep_path] = true
				table.insert(list, dep_path)
			end
		end
	end

	self.dep_array_cache[cache_key] = list
	return list
end

-- -----------------------------------------------------------------
-- Function:	GetConfigsToBuild
-- Description: N/A
-- -----------------------------------------------------------------
function BuildSystem:GetConfigsToBuild()
	local arg = ScriptArgs["config"]
	local config_array = {}

	if arg then
		if arg == "all" then
			config_array = TableDeepCopy(self.config_names)
		else
			local split_configs = string.split(arg, ",")
			for _,v in ipairs(split_configs) do
				if self.configs[v] == nil then
					print("buildsystem: error: config '" .. v .. "' does not exist")
					return {}
				end
				table.insert(config_array, v)
			end
		end
	end

	return config_array
end

-- -----------------------------------------------------------------
-- Function:	GetTargetsToBuild
-- Description: N/A
-- -----------------------------------------------------------------
function BuildSystem:GetTargetsToBuild()
	local arg = ScriptArgs["target"]
	local target_array = {}

	if arg then
		if arg == "all" then
			target_array = TableDeepCopy(self.target_names)
		else
			local split_targets = string.split(arg, ",")
			for _,v in ipairs(split_targets) do
				if self.targets[v] == nil then
					print("buildsystem: error: target '" .. v .. "' does not exist")
					return {}
				end
				table.insert(target_array, v)
			end
		end
	else
		local default_target = self:GetDefaultTarget()
		if default_target then
			table.insert(target_array, default_target)
			print("buildsystem: using default target '" .. default_target .. "'")
		end
	end

	return target_array
end

-- -----------------------------------------------------------------
-- Function:	GetLeafUnitArray
-- Description: N/A
-- -----------------------------------------------------------------
local function GetLeafUnitArray(units)
	local leaf_units = {}
	for path,unit in pairs(units) do
		if unit.automatic == false then
			table.insert(leaf_units, path)
		end
	end
	return leaf_units
end

-- -----------------------------------------------------------------
-- Function:	GetUnitsToBuild
-- Description: N/A
-- -----------------------------------------------------------------
function BuildSystem:GetUnitsToBuild()
	local function FindMatchingUnit(str)
		for path,_ in pairs(self.units) do
			if str == path or str == PathFilename(path) then
				return path
			end
		end
		return nil
	end

	local unit_array = {}

	if ScriptArgs["unit"] then
		local split_units = string.split(ScriptArgs["unit"], ",")
		for _,unit_str in ipairs(split_units) do
			local unit_path = FindMatchingUnit(unit_str)
			if unit_path ~= nil then
				table.insert(unit_array, unit_path)
			else
				print("buildsystem: error: no unit name or path matching '" .. unit_str .. "' found")
				return {}
			end
		end
	else
		local leaf_units = GetLeafUnitArray(self.units)
		for _,path in ipairs(leaf_units) do
			table.insert(unit_array, path)
		end
	end

	table.sort(unit_array)

	return unit_array
end

-- -----------------------------------------------------------------
-- Function:	NewSettings
-- Description: Create a new settings object with default values
-- -----------------------------------------------------------------
function BuildSystem:NewSettings()
	local settings = NewSettings()
	settings.debug = 0 -- Not used but set internally by bam, so clear it
	settings.optimize = 0 -- Not used but set internally by bam, so clear it
	settings.config_ext = ""

	rawset(settings, "compiler", "<unassigned>")
	rawset(settings, "source_dependencies", NewFlagTable())

	return settings
end

-- -----------------------------------------------------------------
-- Function:	ResolveDriverGroups
-- Description: Select one driver per mutually-exclusive group for a linked image
-- -----------------------------------------------------------------
function BuildSystem:ResolveDriverGroups(dep_array, target, unit)
	local driver_groups = target.driver_groups

	-- One pass: highest-priority driver (and whether it ties) per group
	local best = {}
	local tie = {}
	local grouped = false
	for _,dep_path in ipairs(dep_array) do
		local meta = driver_groups[dep_path]
		if meta ~= nil then
			grouped = true
			local current = best[meta.group]
			if current == nil or meta.priority > current.priority then
				best[meta.group] = { path = dep_path, priority = meta.priority }
				tie[meta.group] = false
			elseif meta.priority == current.priority then
				tie[meta.group] = true
			end
		end
	end

	if not grouped then
		return dep_array
	end

	-- A group whose highest priority is shared is ambiguous
	for group,is_tie in pairs(tie) do
		if is_tie then
			local names = {}
			for _,dep_path in ipairs(dep_array) do
				local meta = driver_groups[dep_path]
				if meta ~= nil and meta.group == group then
					table.insert(names, meta.key .. " (" .. dep_path .. ")")
				end
			end
			error(string.format("buildsystem: driver group '%s' has no unique highest-priority driver for '%s', candidates: %s",
				group, unit.path, table.concat(names, ", ")))
		end
	end

	-- Keep ungrouped drivers and each group's winner, drop the rest
	local filtered = {}
	for _,dep_path in ipairs(dep_array) do
		local meta = driver_groups[dep_path]
		if meta == nil or best[meta.group].path == dep_path then
			table.insert(filtered, dep_path)
		end
	end

	return filtered
end

-- -----------------------------------------------------------------
-- Function:	PatchExecutableSubsystem
-- Description: Emit the PE subsystem flag for an MSVC executable from unit.subsystem
-- -----------------------------------------------------------------
local function PatchExecutableSubsystem(settings, unit)
	if not unit.executable then
		return
	end
	if settings.compiler ~= "cl" and settings.compiler ~= "clang-cl" then
		return
	end

	if unit.subsystem == "console" then
		settings.link.flags:Add("/subsystem:console")
	elseif unit.subsystem == "windowed" then
		settings.link.flags:Add("/subsystem:windows")
	else
		error("buildsystem: executable '" .. unit.path .. "' must set self.subsystem to \"console\" or \"windowed\" for windows targets")
	end
end

-- -----------------------------------------------------------------
-- Function:	BuildUnits
-- Description: Builds all units in the build system
-- -----------------------------------------------------------------
function BuildSystem:BuildUnits()
	local input_config_array = self:GetConfigsToBuild()
	if #input_config_array == 0 then
		print("buildsystem: to list accepted arguments use info=1")
		return
	end

	local input_target_array = self:GetTargetsToBuild()
	if #input_target_array == 0 then
		print("buildsystem: to list accepted arguments use info=1")
		return
	end

	local input_unit_array = self:GetUnitsToBuild()
	if #input_unit_array == 0 then
		print("buildsystem: to list accepted arguments use info=1")
		return
	end

	-- Build targets
	for _,t in ipairs(input_target_array) do
		-- Setup target
		local target = self.targets[t]
		target.settings = self:NewSettings()

		for _,hook in ipairs(target.hooks) do
			hook.Execute(target)
		end

		-- Gather all units to build including dependencies
		local unit_to_build = {}
		local unit_info_string = ""
		for i,path in ipairs(input_unit_array) do
			unit_to_build[path] = self.units[path]
			local dep_array = self:BuildDependencyArray(self.units[path], target)
			for _,dep_path in ipairs(dep_array) do
				unit_to_build[dep_path] = self.units[dep_path]
			end

			unit_info_string = unit_info_string .. PathFilename(path)
			if i < #input_unit_array then
				unit_info_string = unit_info_string .. ", "
			end
		end

		-- Print build information
		print(string.format("buildsystem: building units '%s' and %d deps using target='%s', config='%s', option='%s'",
			unit_info_string,
			table.size(unit_to_build) - #input_unit_array,
			target.name,
			table.concat(input_config_array, ", "),
			target:GetEnabledOptionsString()))

		-- Initialize units
		for path,unit in pairs(unit_to_build) do
			unit:Init()
		end

		-- Build configs
		for _,c in ipairs(input_config_array) do
			-- Setup config
			local config = self.configs[c]
			config.output_directory = ".bam/" .. target.name .. "/" .. config.name
			config.settings = target.settings:Copy()
			config.settings.config_ext = ""

			for _,hook in ipairs(config.hooks) do
				hook.Execute(config, target)
			end

			-- Patch and build units
			for path,unit in pairs(unit_to_build) do
				if unit:IncludeInTarget(target) and unit:IncludeInConfig(config) then
					local settings = config.settings:Copy()
					settings.cc.Output = IntermediateOutputObj(target, config)
					settings.lib.Output = IntermediateOutputLib(target, config)
					settings.link.Output = IntermediateOutputExe(target, config)
					settings.dll.Output = IntermediateOutputExe(target, config)
					settings.config_ext = target.settings.config_ext .. config.settings.config_ext

					local dep_array = self:BuildDependencyArray(unit, target, config)

					-- Keep a single driver per mutually-exclusive group for the final linked image
					if unit.executable or unit.shared_library then
						dep_array = self:ResolveDriverGroups(dep_array, target, unit)
					end

					for _,dep_path in ripairs(dep_array) do
						local dep_unit = self.units[dep_path]
						dep_unit:Patch(settings, target, config)
					end

					unit:Patch(settings, target, config)
					unit:PatchLocal(settings, target, config)

					PatchExecutableSubsystem(settings, unit)

					unit:Build(settings)
				end
			end
		end
	end
end

-- -----------------------------------------------------------------
-- Function:	GatherBuildInfo
-- Description:	Gathers build information for a specified target and config
-- -----------------------------------------------------------------
function BuildSystem:GatherBuildInfo(target, config, gather_build_commands)
	local function GatherUnitBuildCommands(unit, settings, build_info)
		-- Save original functions
		local saved_functions = {}
		table.insert(saved_functions, AddJob)
		table.insert(saved_functions, AddDependency)
		table.insert(saved_functions, IsOutput)
		table.insert(saved_functions, StaticLibrary)
		table.insert(saved_functions, SharedLibrary)
		table.insert(saved_functions, Link)
		table.insert(saved_functions, SetFilter)

		-- Override functions used in compilation
		AddJob = function(output, label, command, ...)
			local source_file = command:match("(%S+)$")
			table.insert(build_info.compile_commands, {
				file = source_file,
				output = output,
				command = command,
				compiler = settings.compiler
			})
		end
		AddDependency = function(filename, ...) end
		IsOutput = function() return true end
		StaticLibrary = function() end
		SharedLibrary = function() end
		Link = function() end
		SetFilter = function() end

		-- Build unit and collect command lines
		unit:Build(settings)

		-- Restore functions
		AddJob = table.remove(saved_functions)
		AddDependency = table.remove(saved_functions)
		IsOutput = table.remove(saved_functions)
		StaticLibrary = table.remove(saved_functions)
		SharedLibrary = table.remove(saved_functions)
		Link = table.remove(saved_functions)
		SetFilter = table.remove(saved_functions)
	end

	-- Collect all defines and include paths
	local build_info ={
		defines = {},
		include_paths = {},
		executables = {},
		compile_commands = {}
	}

	-- Silence prints
	local builtin_print = print
	print = function() end

	-- Setup target
	target.settings = self:NewSettings()

	for _,hook in ipairs(target.hooks) do
		hook.Execute(target)
	end

	-- Setup config
	config.output_directory = ".bam/" .. target.name .. "/" .. config.name
	config.settings = target.settings:Copy()
	config.settings.config_ext = ""

	for _,hook in ipairs(config.hooks) do
		hook.Execute(config, target)
	end

	-- Initialize units
	for path,unit in pairs(self.units) do
		unit:Init()
	end

	-- Patch units
	for path,unit in pairs(self.units) do
		if unit:IncludeInTarget(target) and unit:IncludeInConfig(config) then
			local settings = config.settings:Copy()
			settings.cc.Output = IntermediateOutputObj(target, config)
			settings.lib.Output = IntermediateOutputLib(target, config)
			settings.link.Output = IntermediateOutputExe(target, config)
			settings.dll.Output = IntermediateOutputExe(target, config)
			settings.config_ext = target.settings.config_ext .. config.settings.config_ext

			local dep_array = self:BuildDependencyArray(unit, target, config)
			for _,dep_path in ripairs(dep_array) do
				local dep_unit = self.units[dep_path]
				dep_unit:Patch(settings, target, config)
			end

			unit:Patch(settings, target, config)
			unit:PatchLocal(settings, target, config)

			-- Gather build commands
			if gather_build_commands then
				GatherUnitBuildCommands(unit, settings, build_info)
			end

			-- Gather executable pathnames
			if unit.target_name ~= "" then
				local output = IntermediateOutputExe(target, config)(settings, unit.target_name)
				build_info.executables[unit.path] = PathUtil.ToPlatformExecutable(output)
			end

			-- Gather preprocessor defines
			for i,v in ipairs(settings.cc.defines) do
				if not table.contains(build_info.defines, v) then
					table.insert(build_info.defines, v)
				end
			end

			-- Gather include paths
			for i,v in ipairs(settings.cc.includes) do
				local include_path = PathJoin(PathUtil.GetWorkingDirectory(), v)
				if not table.contains(build_info.include_paths, include_path) then
					table.insert(build_info.include_paths, include_path)
				end
			end
		end
	end

	-- Sort
	table.sort(build_info.defines)
	table.sort(build_info.include_paths)
	table.sort(build_info.compile_commands, function(a, b) return a.file < b.file end)

	-- Restore print
	print = builtin_print

	return build_info
end

-- -----------------------------------------------------------------
-- Function:	GatherBuildInfos
-- Description:	Gathers build information for all targets and configs
-- -----------------------------------------------------------------
function BuildSystem:GatherBuildInfos()
	local build_infos = {}
	for _,cid in ipairs(self.config_names) do
		build_infos[cid] = {}
		for _,tid in ipairs(self.target_names) do
			build_infos[cid][tid] = self:GatherBuildInfo(self.targets[tid], self.configs[cid])
		end
	end
	return build_infos
end

-- -----------------------------------------------------------------
-- Function:	GenerateWorkspace
-- Description: Generates workspace files for supported IDEs (e.g. Visual Studio, Visual Studio Code).
-- -----------------------------------------------------------------
function BuildSystem:GenerateWorkspace()
	if #self.projects == 0 then
		print("buildsystem: no projects defined, no workspace generated")
		return
	end
	if not BuildSystem:GetDefaultProject() then
		print("buildsystem: warning: no default project defined")
	end

	local script_path = PathUtil.GetScriptPath()
	local workspace_path = PathUtil.GetWorkspacePathRelative()
	local workspace_keys = table.keys(self.workspaces)
	local arg = ScriptArgs["workspace"]

	-- Create directory
	print("buildsystem: generating workspace in '" .. workspace_path .. "':")
	MakeDirectory(workspace_path)

	-- Copy default files
	CopyFile(PathJoin(script_path, ".editorconfig"), PathJoin(self.framework_root, ".editorconfig"))

	-- Generate
	local interactive_mode = arg == "interactive"

	if interactive_mode then
		-- Interactive mode
		for _,k in ipairs(workspace_keys) do
			local workspace = self.workspaces[k]
			if workspace.prompt and Ask("> " .. workspace.prompt) then
				workspace.Generator(workspace_path)
			end
		end
	else
		-- From command-line argument
		local workspace_keys = string.split(arg, ",")
		for _,k in ipairs(workspace_keys) do
			local workspace = self.workspaces[k]
			if workspace ~= nil then
				workspace.Generator(workspace_path)
			else
				print("buildsystem: unknown workspace target '" .. k .. "'")
				print("buildsystem: to list accepted arguments use info.workspace=1")
				break
			end
		end
	end
end

-- -----------------------------------------------------------------
-- Function:	PrintDependencyTree
-- Description: Prints the dependency tree of a unit as it is built for a target and config
-- -----------------------------------------------------------------
function BuildSystem:PrintDependencyTree(unit, target, config)
	unit:Init()

	local dep_array = self:BuildDependencyArray(unit, target, config)

	-- Drivers that lose their mutually-exclusive group are built but not linked into the image
	local not_linked = {}
	if unit.executable or unit.shared_library then
		local linked = {}
		for _,dep_path in ipairs(self:ResolveDriverGroups(dep_array, target, unit)) do
			linked[dep_path] = true
		end
		for _,dep_path in ipairs(dep_array) do
			if linked[dep_path] == nil then
				not_linked[dep_path] = true
			end
		end
	end

	local expanded = {}

	-- Mirrors the traversal in BuildDependencyArray
	local function PrintUnit(current, indent, include_target_drivers, tag)
		if IsTargetDriverPath(target, current.path) then
			include_target_drivers = false
		end

		local child_paths = {}
		for _,dep_path in ipairs(GetDependencyPaths(current, target, include_target_drivers)) do
			local dep_unit = self.units[dep_path]
			if dep_unit:IncludeInTarget(target) and (config == nil or dep_unit:IncludeInConfig(config)) then
				table.insert(child_paths, dep_path)
			end
		end

		-- Only the first occurrence of a unit lists its dependencies
		if #child_paths > 0 and expanded[current.path] then
			print(indent .. current.path .. tag .. " (see above)")
			return
		end
		expanded[current.path] = true
		print(indent .. current.path .. tag)

		for _,dep_path in ipairs(child_paths) do
			local dep_tags = {}
			if not table.contains(current.dependencies, dep_path) then
				table.insert(dep_tags, "target driver")
			end
			if not_linked[dep_path] then
				table.insert(dep_tags, "not linked, driver group '" .. target.driver_groups[dep_path].group .. "'")
			end
			local dep_tag = #dep_tags > 0 and " [" .. table.concat(dep_tags, ", ") .. "]" or ""
			PrintUnit(self.units[dep_path], indent .. "| ", include_target_drivers, dep_tag)
		end
	end

	local tag = unit.automatic and "" or " [leaf]"
	PrintUnit(unit, "", true, tag .. " (" .. #dep_array .. " deps)")
end

-- -----------------------------------------------------------------
-- Function:	HandleInfoCommands
-- Description: N/A
-- -----------------------------------------------------------------
function BuildSystem:HandleInfoCommands()
	if GetScriptArgBool("info", false) then
		print("buildsystem: printing information about the current script file")

		local leaf_units = GetLeafUnitArray(self.units)
		local project_names = {}
		for _,project in ipairs(self.projects) do
			table.insert(project_names, project.name)
		end

		print("- configs: " .. table.concat(table.keys(self.configs), ", "))
		print("- targets: " .. table.concat(self.target_names, ", "))
		print("- options: " .. table.concat(table.keys(self.options), ", "))
		print("- units (leafs): " .. table.concat(leaf_units, ", "))
		print("- units (dependencies): " .. table.size(self.units) - #leaf_units)
		print("- projects: " .. table.concat(project_names, ", "))
		print("- workspaces: " .. table.concat(table.keys(self.workspaces), ", "))

		return true
	end

	if GetScriptArgBool("info.unit", false) then
		print("buildsystem: listing all units")

		for path,unit in pairs(self.units) do
			unit:Init()

			local properties = {}
			if unit.automatic then
				table.insert(properties, "automatic")
			end
			if unit.executable then
				table.insert(properties, "executable")
			end
			if unit.static_library then
				table.insert(properties, "static_library")
			end
			if unit.dynamic_library then
				table.insert(properties, "dynamic_library")
			end
			print("properties:'" .. table.concat(properties, " ") .. "', path:'" .. path .. "'")
		end

		return true
	end

	if GetScriptArgBool("info.leaf", false) then
		print("buildsystem: listing leaf units")

		local leaf_units = GetLeafUnitArray(self.units)
		for _,path in ipairs(leaf_units) do
			local unit = self.units[path]
			unit:Init()

			local properties = {}
			if unit.executable then
				table.insert(properties, "executable")
			end
			if unit.static_library then
				table.insert(properties, "static_library")
			end
			if unit.dynamic_library then
				table.insert(properties, "dynamic_library")
			end
			print("properties:'" .. table.concat(properties, " ") .. "', path:'" .. path .. "'")
		end

		return true
	end

	if GetScriptArgBool("info.deps", false) then
		local unit_array = self:GetUnitsToBuild()
		if #unit_array == 0 then
			return true
		end

		local target_array = self:GetTargetsToBuild()
		if #target_array == 0 then
			return true
		end

		-- Without config= the tree is not filtered on configuration
		local config_array = {}
		for _,c in ipairs(self:GetConfigsToBuild()) do
			table.insert(config_array, self.configs[c])
		end

		local function PrintTrees(target, config)
			print(string.format("buildsystem: listing unit dependency tree using target='%s', config='%s'", target.name, config and config.name or "*"))
			for _,path in ipairs(unit_array) do
				self:PrintDependencyTree(self.units[path], target, config)
			end
		end

		for _,t in ipairs(target_array) do
			if #config_array == 0 then
				PrintTrees(self.targets[t], nil)
			end
			for _,config in ipairs(config_array) do
				PrintTrees(self.targets[t], config)
			end
		end

		return true
	end

	if GetScriptArgBool("info.targets", false) then
		print("buildsystem: listing targets")

		local default_target = self:GetDefaultTarget()
		for _,name in ipairs(self.target_names) do
			print("- " .. name .. (name == default_target and " (default)" or ""))
		end

		return true
	end

	if GetScriptArgBool("info.project", false) then
		print("buildsystem: listing all projects")

		for _,project in ipairs(self.projects) do
			local str = string.format("- name:'%s', target unit:'%s', source:'%s', user filters:'%s'", project.name, project.target_unit and project.target_unit.path or "", project.source_path, table.concat(project.user_filters, ","))
			if project.default == true then
				str = str .. " (default)"
			end
			print(str)
		end

		return true
	end

	if GetScriptArgBool("info.workspace", false) then
		print("buildsystem: listing workspace targets")
		print("- 'interactive' = Interactive mode")

		local workspace_keys = table.keys(self.workspaces)
		for _,k in ipairs(workspace_keys) do
			print("- '" .. k .. "' = " .. self.workspaces[k].long_name)
		end

		return true
	end

	return false
end

-- -----------------------------------------------------------------
-- Function:	Run
-- Description: Main entry point for the build system
-- -----------------------------------------------------------------
function BuildSystem:Run()
	-- Print help if no arguments are given
	if table.size(ScriptArgs) == 0 then
		print("buildsystem: usage: bam <parameter1>=<argument1> <parameter2>=<argument2> ...")
		print("- config=<name>[,<name2>,...]        // configs to build")
		print("- target=<name>[,<name2>,...]        // targets to build (omit for default target)")
		print("- unit=<name>[,<name2>,...]          // units to build (omit for all leaf units)")
		print("- option=<name>[,<name2>,...]        // enable options (to list accepted options use info=1)")
		print("- postcopy=<path>                    // copy built executables to this directory")
		print("- check=<boolean>                    // check prerequisites without building")
		print("")
		print("- workspace=<name>[,<name2>,...]     // generate workspace for editors (to list accepted options use info.workspace=1)")
		print("- workspace.project=<name>           // if only one project is supported by the editor, build and launch this project")
		print("- workspace.ask_project=<boolean>    // if only one project is supported by the editor, ask which project to build and launch (default 0)")
		print("")
		print("- info=<boolean>                     // print information about the current script file")
		print("- info.deps=<boolean>                // print unit dependency tree (filtered by unit, target and config)")
		print("- info.unit=<boolean>                // list all units")
		print("- info.leaf=<boolean>                // list all leaf units")
		print("- info.targets=<boolean>             // list all targets (the default is marked)")
		print("- info.project=<boolean>             // list all projects")
		print("- info.workspace=<boolean>           // list all workspaces")
		return
	end

	-- Parse options
	self.enabled_options = self:ParseOptionString(ScriptArgs["option"])
	if self.enabled_options == nil then
		return
	end

	-- Import bam_local.lua if existing. This can be used to deoptimize units, add projects and workspaces
	local local_script = PathJoin(PathUtil.GetScriptPath(), "bam_local.lua")
	if FileExists(local_script) then
		Import(local_script)
	end

	-- Prerequisites check
	if GetScriptArgBool("check", false) then
		self:CheckPrerequisites()
		return
	end

	-- Handle info scriptargs
	if self:HandleInfoCommands() then
		return
	end

	-- Workspace generation
	if ScriptArgs["workspace"] then
		self:GenerateWorkspace()
		return
	end

	-- Build units
	self:BuildUnits()
end

TableLock(BuildSystem)

-- Add default options
BuildSystem:AddOption("no-post-copy") -- Disables post copy build step

-- Import workspace generators after buildsystem is defined
Import("ide/visual_studio.lua")
Import("ide/visual_studio_code.lua")
Import("ide/zed.lua")
