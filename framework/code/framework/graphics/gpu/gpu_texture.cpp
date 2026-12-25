// ----------------------------------------------------------------
// File: gpu_texture.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/memory/memory.h>
#include <framework/base/container/arrayview.h>
#include <framework/base/container/string.h>
#include <framework/graphics/raster/bitmap.h>
#include <framework/graphics/raster/bitmaptools.h>
#include "gpu_texture.h"

// ----------------------------------------------------------------
// Function:	PackBitmapMipChains
// Description:	Generates and packs bitmap mip chains one layer at a time
// ----------------------------------------------------------------
static bool PackBitmapMipChains(const FArrayView<const FBitmap>& Bitmaps, int nMipLevels, const void** ppMipData)
{
	const int nBitmaps = Bitmaps.GetNum();
	const int BytesPerPixel = Bitmaps[0].GetBytesPerPixel();
	for (int iMip = 0; iMip < nMipLevels; iMip++)
	{
		const int Width = FMax(1, Bitmaps[0].GetWidth() >> iMip);
		const int Height = FMax(1, Bitmaps[0].GetHeight() >> iMip);
		ppMipData[iMip] = new uint8 [Width * Height * BytesPerPixel * nBitmaps];
	}

	for (int iBitmap = 0; iBitmap < nBitmaps; iBitmap++)
	{
		const FBitmap& Bitmap = Bitmaps[iBitmap];
		const int BaseSize = Bitmap.GetDataSize();
		FMemory::Copy(static_cast<uint8*>(const_cast<void*>(ppMipData[0])) + iBitmap * BaseSize, Bitmap.GetDataPtr(), BaseSize);

		if (nMipLevels <= 1)
			continue;

		FArray<FBitmap> Mips;
		if (!FBitmapTools::GenerateMipmapChain(Bitmap, Mips, FBitmapTools::LMipFilter::BOX) || Mips.GetNum() != nMipLevels - 1)
		{
			for (int iMip = 0; iMip < nMipLevels; iMip++)
			{
				delete[] static_cast<const uint8*>(ppMipData[iMip]);
				ppMipData[iMip] = nullptr;
			}
			return false;
		}

		for (int iMip = 1; iMip < nMipLevels; iMip++)
		{
			const FBitmap& Mip = Mips[iMip - 1];
			const int MipSize = Mip.GetDataSize();
			FMemory::Copy(static_cast<uint8*>(const_cast<void*>(ppMipData[iMip])) + iBitmap * MipSize, Mip.GetDataPtr(), MipSize);
		}
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	TranslateBitmapFormat
// Description:	N/A
// ----------------------------------------------------------------
static FGpuTextureFormat TranslateBitmapFormat(const FBitmap& Bitmap)
{
	switch (Bitmap.GetFormat())
	{
		case FBitmap::FMT_R8_LINEAR:
			return F_GPU_TEXTURE_FORMAT_R8;
		case FBitmap::FMT_RGBA8_SRGB:
			return F_GPU_TEXTURE_FORMAT_SRGB8_A8;
		case FBitmap::FMT_RGBA8_LINEAR:
			return F_GPU_TEXTURE_FORMAT_RGBA8;
		case FBitmap::FMT_R32F_LINEAR:
			return F_GPU_TEXTURE_FORMAT_R32F;
		case FBitmap::FMT_RGBA32F_LINEAR:
			return F_GPU_TEXTURE_FORMAT_RGBA32F;
		case FBitmap::FMT_RGB8_LINEAR:
		case FBitmap::FMT_RGB8_SRGB:
		case FBitmap::FMT_RGB32F_LINEAR:
		case FBitmap::FMT_UNASSIGNED:
		case FBitmap::FMT_PALETTE8_SRGB:
		case FBitmap::MAX_FORMATS:
		default:
			F_ASSERT_MSG(false, "Bitmap format is not supported on GPU");
	}

	return F_GPU_TEXTURE_FORMAT_RGBA8;
}

// ----------------------------------------------------------------
// Function:	LoadBitmap
// Description:	N/A
// ----------------------------------------------------------------
bool FGpuTextureDesc::LoadBitmap(const FBitmap& Bitmap, bool bGenerateMips, bool bTemporaryBitmap)
{
	F_ASSERT(Bitmap.IsValid());
	F_ASSERT(m_Type == F_GPU_TEXTURE_2D);

	// Reject bitmaps that exceed maximum texture size
	if (Bitmap.GetWidth() > F_GPU_MAX_TEXTURE_SIZE || Bitmap.GetHeight() > F_GPU_MAX_TEXTURE_SIZE)
		return false;

	m_Format = TranslateBitmapFormat(Bitmap);
	m_Width = uint16(Bitmap.GetWidth());
	m_Height = uint16(Bitmap.GetHeight());
	m_Flags = bGenerateMips ? F_GPU_TEXTURE_FLAG_MIPMAPS : 0;

	// Use bitmap data directly if it is persistent and no mipmaps are requested, otherwise duplicate the data
	if (!bTemporaryBitmap && !bGenerateMips)
	{
		m_aData[0] = Bitmap.GetDataPtr();
		m_bFreeData = false;
	}
	else
	{
		m_aData[0] = Bitmap.DuplicateData();
		m_bFreeData = true;
	}

	// Generate mipmaps if requested
	if (bGenerateMips)
	{
		FArray<FBitmap> Mips;
		if (!FBitmapTools::GenerateMipmapChain(Bitmap, Mips, FBitmapTools::LMipFilter::BOX))
			return false;
		for (int iMip = 0; iMip < Mips.GetNum(); iMip++)
		{
			m_aData[iMip + 1] = Mips[iMip].DuplicateData();
		}
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	LoadBitmapFile
// Description:	N/A
// ----------------------------------------------------------------
bool FGpuTextureDesc::LoadBitmapFile(const FString& Filepath, bool bGenerateMips)
{
	FBitmap Bitmap;
	if (!Bitmap.Read(Filepath))
		return false;

	return LoadBitmap(Bitmap, bGenerateMips, true);
}

// ----------------------------------------------------------------
// Function:	LoadCubeBitmaps
// Description:	N/A
// ----------------------------------------------------------------
bool FGpuTextureDesc::LoadCubeBitmaps(const FBitmap(&aBitmaps)[6], bool bGenerateMips)
{
	for (int i = 0; i < 6; i++)
	{
		F_ASSERT(aBitmaps[i].IsValid());
		F_ASSERT(aBitmaps[i].GetWidth() == aBitmaps[0].GetWidth());
		F_ASSERT(aBitmaps[i].GetHeight() == aBitmaps[0].GetHeight());
		F_ASSERT(aBitmaps[i].GetFormat() == aBitmaps[0].GetFormat());
	}

	const int Width = aBitmaps[0].GetWidth();
	const int Height = aBitmaps[0].GetHeight();

	// Cubemap faces must be square and within the size limit
	if (Width != Height || Width > F_GPU_MAX_TEXTURE_SIZE)
		return false;

	m_Type = F_GPU_TEXTURE_CUBE;
	m_Format = TranslateBitmapFormat(aBitmaps[0]);
	m_Width = uint16(Width);
	m_Height = uint16(Height);
	m_Depth = 0;
	m_Flags = bGenerateMips ? F_GPU_TEXTURE_FLAG_MIPMAPS : 0;
	m_bFreeData = true;

	const int nMipLevels = bGenerateMips ? FGpuTexture::GetNumMipLevels(m_Width, m_Height, 0) : 1;
	if (!PackBitmapMipChains(aBitmaps, nMipLevels, m_aData))
		return false;

	return true;
}

// ----------------------------------------------------------------
// Function:	LoadCubeBitmapFiles
// Description:	N/A
// ----------------------------------------------------------------
bool FGpuTextureDesc::LoadCubeBitmapFiles(const FString (&aFilepaths)[6], bool bGenerateMips)
{
	FBitmap aBitmaps[6];

	for (int i = 0; i < 6; i++)
	{
		if (!aBitmaps[i].Read(aFilepaths[i]))
			return false;
	}

	return LoadCubeBitmaps(aBitmaps, bGenerateMips);
}

// ----------------------------------------------------------------
// Function:	LoadArrayBitmaps
// Description:	N/A
// ----------------------------------------------------------------
bool FGpuTextureDesc::LoadArrayBitmaps(const FArrayView<const FBitmap>& Bitmaps, bool bGenerateMips)
{
	const int nBitmaps = Bitmaps.GetNum();
	F_ASSERT(nBitmaps > 0 && nBitmaps <= F_GPU_MAX_ARRAY_LAYERS);

	for (int i = 0; i < nBitmaps; i++)
	{
		F_ASSERT(Bitmaps[i].IsValid());
		F_ASSERT(Bitmaps[i].GetWidth() == Bitmaps[0].GetWidth());
		F_ASSERT(Bitmaps[i].GetHeight() == Bitmaps[0].GetHeight());
		F_ASSERT(Bitmaps[i].GetFormat() == Bitmaps[0].GetFormat());
	}

	const int Width = Bitmaps[0].GetWidth();
	const int Height = Bitmaps[0].GetHeight();

	if (Width > F_GPU_MAX_TEXTURE_SIZE || Height > F_GPU_MAX_TEXTURE_SIZE)
		return false;

	m_Type = F_GPU_TEXTURE_2D_ARRAY;
	m_Format = TranslateBitmapFormat(Bitmaps[0]);
	m_Width = uint16(Width);
	m_Height = uint16(Height);
	m_Depth = uint16(nBitmaps);
	m_Flags = bGenerateMips ? F_GPU_TEXTURE_FLAG_MIPMAPS : 0;
	m_bFreeData = true;

	const int nMipLevels = bGenerateMips ? FGpuTexture::GetNumMipLevels(m_Width, m_Height, 0) : 1;
	if (!PackBitmapMipChains(Bitmaps, nMipLevels, m_aData))
		return false;

	return true;
}

// ----------------------------------------------------------------
// Function:	LoadArrayBitmapFiles
// Description:	N/A
// ----------------------------------------------------------------
bool FGpuTextureDesc::LoadArrayBitmapFiles(const FArrayView<const FString>& Filepaths, bool bGenerateMips)
{
	const int nBitmaps = Filepaths.GetNum();
	F_ASSERT(nBitmaps > 0 && nBitmaps <= F_GPU_MAX_ARRAY_LAYERS);

	FArray<FBitmap> Bitmaps;
	Bitmaps.SetNum(nBitmaps);

	for (int i = 0; i < nBitmaps; i++)
	{
		if (!Bitmaps[i].Read(Filepaths[i]))
			return false;
	}

	return LoadArrayBitmaps(Bitmaps, bGenerateMips);
}

// ----------------------------------------------------------------
// Function:	Validate
// Description:	N/A
// ----------------------------------------------------------------
bool FGpuTextureDesc::Validate() const
{
	if (m_Width <= 0 || m_Height <= 0)
		return false;
	if ((m_Flags & F_GPU_TEXTURE_FLAG_STORAGE_RW) && (m_Type != F_GPU_TEXTURE_2D || (m_Format & F_GPU_TEXTURE_BIT_ZFMT)))
		return false;

	// Type-specific validation
	if (m_Type == F_GPU_TEXTURE_3D)
	{
		if (m_Depth <= 0)
			return false;
	}
	else if (m_Type == F_GPU_TEXTURE_CUBE)
	{
		if (m_Width != m_Height)
			return false;
		if (m_Depth != 0)
			return false;
	}
	else if (m_Type == F_GPU_TEXTURE_2D_ARRAY)
	{
		if (m_Depth <= 0)
			return false;
	}
	else // F_GPU_TEXTURE_2D
	{
		if (m_Depth != 0)
			return false;
	}

	// Data is optional, if base level is absent all levels must be absent
	if (m_aData[0] == nullptr)
	{
		for (int i = 1; i < F_GPU_MAX_MIP_LEVELS; i++)
		{
			if (m_aData[i] != nullptr)
				return false;
		}
		return true;
	}

	// Base level is present
	const bool bMipmaps = (m_Flags & F_GPU_TEXTURE_FLAG_MIPMAPS) != 0;
	const int MipDepth = m_Type == F_GPU_TEXTURE_3D ? int(m_Depth) : 0;
	const int nMipLevels = FGpuTexture::GetNumMipLevels(m_Width, m_Height, MipDepth);
	const int nExpectedLevels = bMipmaps ? nMipLevels : 1;

	for (int i = 0; i < F_GPU_MAX_MIP_LEVELS; i++)
	{
		const bool bExpected = i < nExpectedLevels;
		const bool bPresent = m_aData[i] != nullptr;
		if (bExpected != bPresent)
			return false;
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	GetMipDataSize
// Description:	N/A
// ----------------------------------------------------------------
size_t FGpuTextureDesc::GetMipDataSize(int iMip) const
{
	int nLayers = 1;
	if (m_Type == F_GPU_TEXTURE_CUBE)
		nLayers = F_GPU_CUBE_FACE_COUNT;
	else if (m_Type == F_GPU_TEXTURE_2D_ARRAY)
		nLayers = int(m_Depth);
	else if (m_Type == F_GPU_TEXTURE_3D)
		nLayers = FMax(1, int(m_Depth) >> iMip);

	const int Width = FMax(1, int(m_Width) >> iMip);
	const int Height = FMax(1, int(m_Height) >> iMip);

	return size_t(Width) * Height * nLayers * FGpuTexture::GetFormatBytesPerPixel(m_Format);
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------
// Function:	FGpuTexture
// Description:	Initialize from a descriptor
// ----------------------------------------------------------------
FGpuTexture::FGpuTexture(const FGpuTextureDesc& Desc)
{
	m_Type = Desc.m_Type;
	m_Format = Desc.m_Format;
	m_Width = Desc.m_Width;
	m_Height = Desc.m_Height;
	m_Depth = Desc.m_Depth;
	m_Flags = Desc.m_Flags;
}

// ----------------------------------------------------------------
// Function:	GetNumMipLevels
// Description:	N/A
// ----------------------------------------------------------------
int FGpuTexture::GetNumMipLevels(int Width, int Height, int Depth)
{
	F_ASSERT(Width > 0 && Height > 0 && Depth >= 0);
	uint32 Size = uint32(FMax3(Width, Height, Depth));
	int NumLevels = 1;
	while (Size > 1)
	{
		Size >>= 1;
		NumLevels++;
	}
	return NumLevels;
}

// ----------------------------------------------------------------
// Function:	GetFormatBytesPerPixel
// Description:	N/A
// ----------------------------------------------------------------
int FGpuTexture::GetFormatBytesPerPixel(FGpuTextureFormat Format)
{
	switch (Format)
	{
		case F_GPU_TEXTURE_FORMAT_R8:				return 1;
		case F_GPU_TEXTURE_FORMAT_RG8:				return 2;
		case F_GPU_TEXTURE_FORMAT_RGBA8:			return 4;
		case F_GPU_TEXTURE_FORMAT_R16:				return 2;
		case F_GPU_TEXTURE_FORMAT_RG16:				return 4;
		case F_GPU_TEXTURE_FORMAT_RGBA16:			return 8;
		case F_GPU_TEXTURE_FORMAT_RGB10_A2:			return 4;
		case F_GPU_TEXTURE_FORMAT_SRGB8_A8:			return 4;
		case F_GPU_TEXTURE_FORMAT_R16F:				return 2;
		case F_GPU_TEXTURE_FORMAT_RG16F:			return 2*2;
		case F_GPU_TEXTURE_FORMAT_RGBA16F:			return 4*2;
		case F_GPU_TEXTURE_FORMAT_R32F:				return 4;
		case F_GPU_TEXTURE_FORMAT_RG32F:			return 8;
		case F_GPU_TEXTURE_FORMAT_RGBA32F:			return 4*4;
		case F_GPU_TEXTURE_FORMAT_R11F_G11F_B10F:	return 4;
		case F_GPU_TEXTURE_FORMAT_R16UI:			return 2;
		case F_GPU_TEXTURE_FORMAT_R32UI:			return 4;
		case F_GPU_TEXTURE_FORMAT_RGBA8UI:			return 4;
		case F_GPU_TEXTURE_FORMAT_RGBA16UI:			return 8;
		case F_GPU_TEXTURE_FORMAT_RGBA32UI:			return 16;
		case F_GPU_TEXTURE_FORMAT_R32I:				return 4;
		case F_GPU_TEXTURE_FORMAT_RGBA32I:			return 16;
		case F_GPU_TEXTURE_FORMAT_Z16:				return 2;
		case F_GPU_TEXTURE_FORMAT_Z24:				return 3;
		case F_GPU_TEXTURE_FORMAT_Z32F:				return 4;
		case F_GPU_TEXTURE_FORMAT_Z24_S8:			return 4;
		case F_GPU_TEXTURE_FORMAT_Z32F_S8:			return 8;
	}

	F_BREAKPOINT;
	return 0;
}

// ----------------------------------------------------------------
// Function:	IsIntegerFormat
// Description:	N/A
// ----------------------------------------------------------------
bool FGpuTexture::IsIntegerFormat(FGpuTextureFormat Format)
{
	switch (Format)
	{
		case F_GPU_TEXTURE_FORMAT_R16UI:
		case F_GPU_TEXTURE_FORMAT_R32UI:
		case F_GPU_TEXTURE_FORMAT_RGBA8UI:
		case F_GPU_TEXTURE_FORMAT_RGBA16UI:
		case F_GPU_TEXTURE_FORMAT_RGBA32UI:
		case F_GPU_TEXTURE_FORMAT_R32I:
		case F_GPU_TEXTURE_FORMAT_RGBA32I:
			return true;
		default:
			return false;
	}
}

// ----------------------------------------------------------------
// Function:	ResolveTexture
// Description:	Resolve queued-resource indirection and return the native texture
// ----------------------------------------------------------------
FGpuTexture* FGpuTexture::ResolveTexture(FGpuTexture* pTexture)
{
	if (pTexture == nullptr)
		return nullptr;

	FGpuTexture* pResolved = pTexture->ResolveTexture();

	// A queued texture resolves to the placeholder until it is resident, so this is never null
	F_ASSERT_MSG(pResolved != nullptr, "Using a GPU texture that does not resolve");

	return pResolved;
}
