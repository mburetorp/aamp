-- -----------------------------------------------------------------
-- Function:	Target:Execute
-- Description: N/A
-- -----------------------------------------------------------------
function Target:Execute()
	self.settings.cc.defines:Add("F_PLATFORM_POSIX=1")
	self.settings.cc.defines:Add("F_PLATFORM_MACOS=1")
	self.settings.cc.defines:Add("F_CPU_ENDIAN_LITTLE=1")
	self.settings.cc.defines:Add("F_CPU_FEATURE_64BIT=1")
	self.settings.cc.defines:Add("_FILE_OFFSET_BITS=64")

	-- Architecture
	if arch == "arm64" then
		self.settings.cc.defines:Add("F_CPU_ARCH_ARM=1")
		self.settings.cc.defines:Add("F_CPU_SIMD_NEON=1")
	elseif arch == "amd64" then
		self.settings.cc.defines:Add("F_CPU_ARCH_X86=1")
		self.settings.cc.defines:Add("F_CPU_SIMD_SSE=1")
		self.settings.cc.flags:Add("-march=x86-64-v2")
	else
		error("unsupported architecture '" .. arch .. "'")
	end

	-- Compiler
	SetCompilerClang(self.settings)
end
