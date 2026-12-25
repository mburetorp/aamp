Unit:Using("../../consoleapp")
Unit:Using("../../input")

function Unit:IncludeInTarget(target)
	return family == "windows"
end

function Unit:Patch(settings, target, config)
	self:DefaultPatch(settings, target, config)

	settings.cc.defines:Add("F_WITH_INPUTDRV_WINCONSOLE=1")
end
