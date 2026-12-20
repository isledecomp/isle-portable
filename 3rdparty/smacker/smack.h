#ifndef SMACK_H
#define SMACK_H

#include <stdint.h>

typedef uint8_t u8;
typedef uint32_t u32;

typedef struct SmackTag {
	u32 Version;
	u32 Width;
	u32 Height;
	u32 Frames;
	u32 MSPerFrame;
	u32 SmackerType;
	u32 LargestInTrack[7];
	u32 tablesize;
	u32 codesize;
	u32 absize;
	u32 detailsize;
	u32 typesize;
	u32 TrackType[7];
	u32 extra;
	u32 NewPalette;
	u8 Palette[772];
	u32 FrameNum;
	u32 LastRectx;
	u32 LastRecty;
	u32 LastRectw;
	u32 LastRecth;
	u32 OpenFlags;
	u32 LeftOfs;
	u32 TopOfs;
} Smack;

#define SmackHeaderSize(smk) ((((u8*) &((smk)->extra)) - ((u8*) (smk))) + 4)

#endif
