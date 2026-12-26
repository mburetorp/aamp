// ----------------------------------------------------------------
// File: version.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#define A_VERSION_MAJOR 3
#define A_VERSION_MINOR 1
#define A_VERSION_PATCH 0

// Resource compiler includes this file without base.h
#ifndef F_TO_STRING
#	define F_TO_STRING2(x) #x
#	define F_TO_STRING(x) F_TO_STRING2(x)
#endif

#define A_VERSION "v" F_TO_STRING(A_VERSION_MAJOR) "." F_TO_STRING(A_VERSION_MINOR) "." F_TO_STRING(A_VERSION_PATCH)
