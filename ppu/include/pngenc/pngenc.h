/*! \file pngenc.h
 \brief PNG encoder (the cellPngEnc library).

  Load the library first: sysModuleLoad(SYSMODULE_PNGENC).  The usual order
  is pngEncQueryAttr (memory needed for a configuration), pngEncOpen with
  that much memory, then for each picture pngEncWaitForInput,
  pngEncEncodePicture, pngEncWaitForOutput and pngEncGetStreamInfo; at the
  end pngEncClose.  Link with -lpngenc.
*/

#ifndef __PNGENC_H__
#define __PNGENC_H__

#include <ppu-types.h>

#define PNGENC_ERROR_ARG                0x80611291
#define PNGENC_ERROR_SEQ                0x80611292
#define PNGENC_ERROR_BUSY               0x80611293
#define PNGENC_ERROR_EMPTY              0x80611294
#define PNGENC_ERROR_RESET              0x80611295
#define PNGENC_ERROR_FATAL              0x80611296
#define PNGENC_ERROR_STREAM_ABORT       0x806112A1
#define PNGENC_ERROR_STREAM_SKIP        0x806112A2
#define PNGENC_ERROR_STREAM_OVERFLOW    0x806112A3
#define PNGENC_ERROR_STREAM_FILE_OPEN   0x806112A4

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
	PNGENC_COLOR_SPACE_GRAYSCALE = 1,
	PNGENC_COLOR_SPACE_RGB = 2,
	PNGENC_COLOR_SPACE_PALETTE = 4,
	PNGENC_COLOR_SPACE_GRAYSCALE_ALPHA = 9,
	PNGENC_COLOR_SPACE_RGBA = 10,
	PNGENC_COLOR_SPACE_ARGB = 20
} pngEncColorSpace;

/*! \brief 0 (none) to 9 (best). */
typedef enum
{
	PNGENC_COMPR_LEVEL_0 = 0,
	PNGENC_COMPR_LEVEL_1,
	PNGENC_COMPR_LEVEL_2,
	PNGENC_COMPR_LEVEL_3,
	PNGENC_COMPR_LEVEL_4,
	PNGENC_COMPR_LEVEL_5,
	PNGENC_COMPR_LEVEL_6,
	PNGENC_COMPR_LEVEL_7,
	PNGENC_COMPR_LEVEL_8,
	PNGENC_COMPR_LEVEL_9
} pngEncCompressionLevel;

/*! \brief Filters to try (or'ed). */
typedef enum
{
	PNGENC_FILTER_TYPE_NONE = 0x08,
	PNGENC_FILTER_TYPE_SUB = 0x10,
	PNGENC_FILTER_TYPE_UP = 0x20,
	PNGENC_FILTER_TYPE_AVG = 0x40,
	PNGENC_FILTER_TYPE_PAETH = 0x80,
	PNGENC_FILTER_TYPE_ALL = 0xF8
} pngEncFilterType;

typedef enum
{
	PNGENC_CHUNK_TYPE_PLTE = 0,
	PNGENC_CHUNK_TYPE_TRNS,
	PNGENC_CHUNK_TYPE_CHRM,
	PNGENC_CHUNK_TYPE_GAMA,
	PNGENC_CHUNK_TYPE_ICCP,
	PNGENC_CHUNK_TYPE_SBIT,
	PNGENC_CHUNK_TYPE_SRGB,
	PNGENC_CHUNK_TYPE_TEXT,
	PNGENC_CHUNK_TYPE_BKGD,
	PNGENC_CHUNK_TYPE_HIST,
	PNGENC_CHUNK_TYPE_PHYS,
	PNGENC_CHUNK_TYPE_SPLT,
	PNGENC_CHUNK_TYPE_TIME,
	PNGENC_CHUNK_TYPE_OFFS,
	PNGENC_CHUNK_TYPE_PCAL,
	PNGENC_CHUNK_TYPE_SCAL,
	PNGENC_CHUNK_TYPE_UNKNOWN
} pngEncChunkType;

/*! \brief Where the PNG goes: a file or a buffer. */
typedef enum
{
	PNGENC_LOCATION_FILE = 0,
	PNGENC_LOCATION_BUFFER
} pngEncLocation;

typedef u32 pngEncHandle;

typedef struct _pngenc_ex_param
{
	s32 index;
	s32 *value ATTRIBUTE_PRXPTR;
} pngEncExParam;

typedef struct _pngenc_config
{
	u32 maxWidth;
	u32 maxHeight;
	u32 maxBitDepth;
	u8 enableSpu;
	u8 padding[3];
	u32 addMemSize;
	pngEncExParam *exParamList ATTRIBUTE_PRXPTR;
	u32 exParamNum;
} pngEncConfig;

typedef struct _pngenc_attr
{
	u32 memSize;            /*!< memory pngEncOpen needs */
	u8 cmdQueueDepth;
	u8 padding[3];
	u32 versionUpper;
	u32 versionLower;
} pngEncAttr;

typedef struct _pngenc_resource
{
	void *memAddr ATTRIBUTE_PRXPTR;
	u32 memSize;
	s32 ppuThreadPriority;
	s32 spuThreadPriority;
} pngEncResource;

typedef struct _pngenc_resource_ex
{
	void *memAddr ATTRIBUTE_PRXPTR;
	u32 memSize;
	s32 ppuThreadPriority;
	void *spurs ATTRIBUTE_PRXPTR;       /*!< a Spurs instance */
	u8 priority[8];
} pngEncResourceEx;

typedef struct _pngenc_picture
{
	u32 width;
	u32 height;
	u32 pitchWidth;                     /*!< bytes per line */
	u32 colorSpace;                     /*!< pngEncColorSpace */
	u32 bitDepth;
	u8 packedPixel;
	u8 padding[3];
	void *pictureAddr ATTRIBUTE_PRXPTR;
	u64 userData;
} pngEncPicture;

typedef struct _pngenc_ancillary_chunk
{
	u32 chunkType;                      /*!< pngEncChunkType */
	void *chunkData ATTRIBUTE_PRXPTR;
} pngEncAncillaryChunk;

typedef struct _pngenc_encode_param
{
	u8 enableSpu;
	u8 padding[3];
	u32 encodeColorSpace;               /*!< pngEncColorSpace */
	u32 compressionLevel;               /*!< pngEncCompressionLevel */
	u32 filterType;                     /*!< pngEncFilterType */
	pngEncAncillaryChunk *ancillaryChunkList ATTRIBUTE_PRXPTR;
	u32 ancillaryChunkNum;
} pngEncEncodeParam;

typedef struct _pngenc_output_param
{
	u32 location;                       /*!< pngEncLocation */
	const char *streamFileName ATTRIBUTE_PRXPTR;
	void *streamAddr ATTRIBUTE_PRXPTR;
	u32 limitSize;
} pngEncOutputParam;

typedef struct _pngenc_stream_info
{
	s32 state;
	u32 location;                       /*!< pngEncLocation */
	const char *streamFileName ATTRIBUTE_PRXPTR;
	void *streamAddr ATTRIBUTE_PRXPTR;
	u32 limitSize;
	u32 streamSize;                     /*!< bytes of PNG written */
	u32 processedLine;
	u64 userData;
} pngEncStreamInfo;

s32 pngEncQueryAttr(const pngEncConfig *config, pngEncAttr *attr);
s32 pngEncOpen(const pngEncConfig *config, const pngEncResource *resource, pngEncHandle *handle);
s32 pngEncOpenEx(const pngEncConfig *config, const pngEncResourceEx *resource, pngEncHandle *handle);
s32 pngEncClose(pngEncHandle handle);
s32 pngEncWaitForInput(pngEncHandle handle, u8 block);
s32 pngEncEncodePicture(pngEncHandle handle, const pngEncPicture *picture,
                        const pngEncEncodeParam *encodeParam, const pngEncOutputParam *outputParam);
s32 pngEncWaitForOutput(pngEncHandle handle, u32 *streamInfoNum, u8 block);
s32 pngEncGetStreamInfo(pngEncHandle handle, pngEncStreamInfo *streamInfo);
s32 pngEncReset(pngEncHandle handle);

#ifdef __cplusplus
	}
#endif

#endif
