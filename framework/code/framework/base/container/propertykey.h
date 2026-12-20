// ----------------------------------------------------------------
// File: propertykey.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/hash/hashtraits.h>
#include <framework/base/hash/stringhash.h>
#include <framework/base/container/string.h>
#include <framework/base/container/stringview.h>

// ----------------------------------------------------------------
// Class:		FHashKey
// Description:	Case-insensitive FStringHash, canonicalized to uppercase
// ----------------------------------------------------------------
class FHashKey : public FStringHash
{
	template <int N>
	class LUpperCaseLiteral
	{
	public:
		// Construct from a char array
		constexpr LUpperCaseLiteral(const char(&Str)[N]) : m_aData{}
		{
			for (int i = 0; i < N; i++)
				m_aData[i] = (Str[i] >= 'a' && Str[i] <= 'z') ? char(Str[i] - ('a' - 'A')) : Str[i];
		}
		// Returns pointer to the uppercased string
		constexpr const char* GetPtr() const { return m_aData; }

	private:
		char m_aData[N];
	};

public:
	// Constructs an empty key
	constexpr FHashKey() = default;
	// Constructs a key from a precomputed hash value
	F_INLINE constexpr explicit FHashKey(LHashType Hash) : FStringHash(Hash) { }
	// Constructs a key from a string literal, uppercased at compile time
	template <int N> F_INLINE constexpr FHashKey(const char (&Str)[N]) : FStringHash(LUpperCaseLiteral<N>(Str).GetPtr()) { }
	// Constructs a key from an FString, uppercased before hashing
	F_INLINE FHashKey(const FString& Str) : FStringHash(FStringUpper(Str)) { }

	// Returns true if the key is non-empty
	F_INLINE constexpr bool IsValidKey() const { return IsSet(); }
	// Returns true if the key is empty
	F_INLINE constexpr bool IsEmptyKey() const { return IsEmpty(); }

	// Returns a key for an unnamed property map entry, using the index directly as the hash
	static constexpr FHashKey GenerateSequential(int Index) { return FHashKey(LHashType(Index)); }
};

// ----------------------------------------------------------------
// Class:		FStringKey
// Description:	Case-insensitive property map key that keeps the casing it was given
// ----------------------------------------------------------------
class FStringKey : public FString
{
public:
	// Constructs an empty key
	F_INLINE FStringKey() : FString() { }
	// Constructs a key from a null terminated char array
	F_INLINE FStringKey(const char* pStr) : FString(pStr) { }
	// Constructs a key from an FString
	F_INLINE FStringKey(const FString& Str) : FString(Str) { }
	// Constructs a key from an FStaticString
	F_INLINE FStringKey(const FStaticString& Str) : FString(Str) { }

	// Returns true if the keys are equal when case is ignored
	F_INLINE bool operator == (const FStringKey& Other) const { return CompareKeys(*this, Other) == 0; }
	// Returns true if the strings are equal when case is ignored
	F_INLINE bool operator == (const FString& Other) const { return CompareKeys(*this, Other) == 0; }
	// Returns true if the strings are equal when case is ignored
	F_INLINE bool operator == (const char* pOther) const { return CompareKeys(*this, pOther) == 0; }
	// Returns true if the keys differ when case is ignored
	F_INLINE bool operator != (const FStringKey& Other) const { return CompareKeys(*this, Other) != 0; }
	// Returns true if the strings differ when case is ignored
	F_INLINE bool operator != (const FString& Other) const { return CompareKeys(*this, Other) != 0; }
	// Returns true if the strings differ when case is ignored
	F_INLINE bool operator != (const char* pOther) const { return CompareKeys(*this, pOther) != 0; }
	// Orders keys by their uppercased characters
	F_INLINE bool operator < (const FString& Other) const { return CompareKeys(*this, Other) < 0; }

	// Returns a key for an unnamed property map entry, the index formatted as a string
	static FStringKey GenerateSequential(int Index);
	// Compare keys in uppercase to preserve the original sort order
	static int CompareKeys(const FStringView& Key0, const FStringView& Key1);

	// Returns true if the strings are equal when case is ignored, which FString::operator == would otherwise compare with case
	friend F_INLINE bool operator == (const FString& String, const FStringKey& Key) { return CompareKeys(String, Key) == 0; }
	// Returns true if the strings differ when case is ignored
	friend F_INLINE bool operator != (const FString& String, const FStringKey& Key) { return CompareKeys(String, Key) != 0; }
};

// ----------------------------------------------------------------
// Struct:		FHashTraits<FHashKey>
// Description:	Specialization for FHashKey (already contains hash)
// ----------------------------------------------------------------
template <>
struct FHashTraits<FHashKey>
{
	static F_INLINE uint32 Hash(const FHashKey& Key) { return Key.GetHash(); }
	static F_INLINE bool IsEqual(const FHashKey& A, const FHashKey& B) { return A == B; }
};

// ----------------------------------------------------------------
// Struct:		FHashTraits<FStringKey>
// Description:	Specialization for FStringKey, hashed the same way as FHashKey
// ----------------------------------------------------------------
template <>
struct FHashTraits<FStringKey>
{
	static F_INLINE uint32 Hash(const FStringKey& Key) { return FHashKey(Key).GetHash(); }
	static F_INLINE bool IsEqual(const FStringKey& A, const FStringKey& B) { return A == B; }
};
