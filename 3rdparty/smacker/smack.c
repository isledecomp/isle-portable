#include "smack.h"

#include "smacker.c"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SMACK_TREES_OFFSET 0x1000

#define SMACK_BUFFER_IMAGE 0x04
#define SMACK_BUFFER_PITCH 0x18
#define SMACK_BUFFER_RECT_STATE 0x20
#define SMACK_BUFFER_WIDTH 0x24
#define SMACK_BUFFER_HEIGHT 0x28
#define SMACK_BUFFER_RECT_X 0x2c
#define SMACK_BUFFER_RECT_Y 0x30
#define SMACK_BUFFER_RECT_INDEX 0x34
#define SMACK_BUFFER_FLAGS 0x38

#define SMACK_RECT_DONE 0
#define SMACK_RECT_WRAPPED 1
#define SMACK_RECT_STARTED 2

#define SMACK_BLOCK_MONO 0
#define SMACK_BLOCK_FULL 1
#define SMACK_BLOCK_VOID 2
#define SMACK_BLOCK_SOLID 3

typedef struct SmackTables {
	struct smk_huff16_t trees[4];
	u8 valid;
} SmackTables;

u32 SmackGetSizeTables(void);
void SmackDoTables(
	u8* p_huffmanTrees,
	u8* p_huffmanTables,
	u32 p_codeSize,
	u32 p_abSize,
	u32 p_detailSize,
	u32 p_typeSize
);
void SmackDoFrameToBuffer(u8* p_source, u8* p_huffmanTables, u8* p_frameBuffer);
u32 SmackGetSizeDeltas(u32 p_width, u32 p_height);
u8 SmackGetRect(u8* p_frameBuffer, u32* p_rect);

static u32 SmackRead32(const u8* p_data)
{
	u32 value;
	memcpy(&value, p_data, sizeof(value));
	return value;
}

static void SmackWrite32(u8* p_data, u32 p_value)
{
	memcpy(p_data, &p_value, sizeof(p_value));
}

static void SmackInitBits(struct smk_bit_t* p_bits, const u8* p_data)
{
	p_bits->buffer = p_data;
	p_bits->end = (const unsigned char*) UINTPTR_MAX;
	p_bits->bit_num = 0;
}

static u32 SmackGetFlagCapacity(const u8* p_frameBuffer)
{
	return SmackGetSizeDeltas(
			   SmackRead32(p_frameBuffer + SMACK_BUFFER_WIDTH),
			   SmackRead32(p_frameBuffer + SMACK_BUFFER_HEIGHT)
		   ) +
		   32 - SMACK_BUFFER_FLAGS;
}

static u8 SmackGetFlag(const u8* p_frameBuffer, u32 p_index)
{
	if (p_index >= SmackGetFlagCapacity(p_frameBuffer)) {
		return 0;
	}

	return p_frameBuffer[SMACK_BUFFER_FLAGS + p_index];
}

static void SmackMarkFlags(u8* p_frameBuffer, u32* p_marked, u32 p_position, u8 p_changed)
{
	u32 capacity = SmackGetFlagCapacity(p_frameBuffer);
	u32 from, to;

	if (*p_marked > p_position) {
		return;
	}

	from = *p_marked >> 4;
	to = p_changed ? (p_position + 15) >> 4 : p_position >> 4;
	*p_marked = to << 4;

	for (; from < to && from < capacity; from++) {
		p_frameBuffer[SMACK_BUFFER_FLAGS + from] = p_changed;
	}
}

static u32 SmackGetRunLength(int p_type)
{
	u32 index = (p_type >> 2) & 0x3f;
	return index < 59 ? index + 1 : 128 << (index - 59);
}

static void SmackDecodeBlock(int p_type, struct smk_huff16_t* p_trees, struct smk_bit_t* p_bits, u8* p_out, u32 p_pitch)
{
	int row, column, value, map;

	switch (p_type & 3) {
	case SMACK_BLOCK_MONO:
		value = smk_huff16_lookup(&p_trees[SMK_TREE_MCLR], p_bits);
		map = smk_huff16_lookup(&p_trees[SMK_TREE_MMAP], p_bits);

		for (row = 0; row < 4; row++, p_out += p_pitch) {
			for (column = 0; column < 4; column++, map >>= 1) {
				p_out[column] = (map & 1) ? (value >> 8) : (value & 0xff);
			}
		}
		break;
	case SMACK_BLOCK_FULL:
		for (row = 0; row < 4; row++, p_out += p_pitch) {
			value = smk_huff16_lookup(&p_trees[SMK_TREE_FULL], p_bits);
			p_out[2] = value & 0xff;
			p_out[3] = value >> 8;
			value = smk_huff16_lookup(&p_trees[SMK_TREE_FULL], p_bits);
			p_out[0] = value & 0xff;
			p_out[1] = value >> 8;
		}
		break;
	case SMACK_BLOCK_SOLID:
		for (row = 0; row < 4; row++, p_out += p_pitch) {
			memset(p_out, p_type >> 8, 4);
		}
		break;
	}
}

u32 SmackGetSizeTables(void)
{
	return (u32) (sizeof(SmackTables) + 4 * sizeof(unsigned int));
}

void SmackDoTables(
	u8* p_huffmanTrees,
	u8* p_huffmanTables,
	u32 p_codeSize,
	u32 p_abSize,
	u32 p_detailSize,
	u32 p_typeSize
)
{
	SmackTables* tables = (SmackTables*) p_huffmanTables;
	unsigned int* nodes = (unsigned int*) (tables + 1);
	u32 sizes[4];
	struct smk_bit_t bits;
	int i;

	sizes[SMK_TREE_MMAP] = p_codeSize;
	sizes[SMK_TREE_MCLR] = p_abSize;
	sizes[SMK_TREE_FULL] = p_detailSize;
	sizes[SMK_TREE_TYPE] = p_typeSize;

	memset(tables, 0, sizeof(*tables));
	SmackInitBits(&bits, p_huffmanTrees + SMACK_TREES_OFFSET);

	for (i = 0; i < 4; i++) {
		struct smk_huff16_t* tree = &tables->trees[i];
		size_t count;

		if (!smk_huff16_build(tree, &bits, sizes[i])) {
			return;
		}

		count = tree->size ? tree->size : 1;
		memcpy(nodes, tree->tree, count * sizeof(*nodes));
		free(tree->tree);
		tree->tree = nodes;
		nodes += count;
	}

	tables->valid = 1;
}

void SmackDoFrameToBuffer(u8* p_source, u8* p_huffmanTables, u8* p_frameBuffer)
{
	SmackTables* tables = (SmackTables*) p_huffmanTables;
	u32 pitch = SmackRead32(p_frameBuffer + SMACK_BUFFER_PITCH);
	u32 columns = SmackRead32(p_frameBuffer + SMACK_BUFFER_WIDTH) / 4;
	u32 blocks = columns * (SmackRead32(p_frameBuffer + SMACK_BUFFER_HEIGHT) / 4);
	u32 block = 0;
	u32 position = 0;
	u32 marked = 0;
	struct smk_bit_t bits;
	u8* image;
	int i;

	memcpy(&image, p_frameBuffer + SMACK_BUFFER_IMAGE, sizeof(image));
	SmackWrite32(p_frameBuffer + SMACK_BUFFER_RECT_STATE, 0);
	SmackWrite32(p_frameBuffer + SMACK_BUFFER_RECT_X, 0);
	SmackWrite32(p_frameBuffer + SMACK_BUFFER_RECT_Y, 0);

	if (!tables->valid) {
		memset(p_frameBuffer + SMACK_BUFFER_FLAGS, 0, SmackGetFlagCapacity(p_frameBuffer));
		return;
	}

	for (i = 0; i < 4; i++) {
		memset(tables->trees[i].cache, 0, sizeof(tables->trees[i].cache));
	}

	SmackInitBits(&bits, p_source);

	while (block < blocks) {
		int type = smk_huff16_lookup(&tables->trees[SMK_TREE_TYPE], &bits);
		u32 run = SmackGetRunLength(type);

		position += run;
		SmackMarkFlags(p_frameBuffer, &marked, position, (type & 3) != SMACK_BLOCK_VOID);

		for (; run > 0 && block < blocks; run--, block++) {
			SmackDecodeBlock(
				type,
				tables->trees,
				&bits,
				image + (block / columns) * 4 * pitch + (block % columns) * 4,
				pitch
			);
		}
	}
}

u32 SmackGetSizeDeltas(u32 p_width, u32 p_height)
{
	return ((p_width * p_height) >> 8) + 0x20;
}

u8 SmackGetRect(u8* p_frameBuffer, u32* p_rect)
{
	u8* state = p_frameBuffer + SMACK_BUFFER_RECT_STATE;
	u32 width = SmackRead32(p_frameBuffer + SMACK_BUFFER_WIDTH);
	u32 height = SmackRead32(p_frameBuffer + SMACK_BUFFER_HEIGHT);
	u32 index = SmackRead32(p_frameBuffer + SMACK_BUFFER_RECT_INDEX);
	u32 x = SmackRead32(p_frameBuffer + SMACK_BUFFER_RECT_X);
	u32 y = SmackRead32(p_frameBuffer + SMACK_BUFFER_RECT_Y);

	if (state[SMACK_RECT_DONE]) {
		return 0;
	}

	if (state[SMACK_RECT_WRAPPED]) {
		if (y >= height) {
			goto done;
		}

		p_rect[0] = 0;
		p_rect[1] = y;
		p_rect[3] = 4;

		if (x >= width) {
			p_rect[2] = width;
			SmackWrite32(p_frameBuffer + SMACK_BUFFER_RECT_X, x - width);
			SmackWrite32(p_frameBuffer + SMACK_BUFFER_RECT_Y, y + 4);
			return 1;
		}

		state[SMACK_RECT_WRAPPED] = 0;
		p_rect[2] = x;

		if (!SmackGetFlag(p_frameBuffer, index) && !SmackGetFlag(p_frameBuffer, index + 1)) {
			return 1;
		}
	}
	else {
		if (!state[SMACK_RECT_STARTED]) {
			index = 0;
			state[SMACK_RECT_STARTED] = 1;
		}

		if (y >= height) {
			goto done;
		}

		while (!SmackGetFlag(p_frameBuffer, index)) {
			index++;
			x += 64;

			while (x >= width) {
				y += 4;

				if (y >= height) {
					goto done;
				}

				x -= width;
			}
		}

		SmackWrite32(p_frameBuffer + SMACK_BUFFER_RECT_Y, y);
		p_rect[0] = x;
		p_rect[1] = y;
		p_rect[2] = 0;
		p_rect[3] = 4;
	}

	for (;;) {
		u32 end = x + 64;
		index++;

		if (end >= width) {
			end -= width;
			SmackWrite32(p_frameBuffer + SMACK_BUFFER_RECT_X, end);
			SmackWrite32(p_frameBuffer + SMACK_BUFFER_RECT_Y, y + 4);

			if (end) {
				state[SMACK_RECT_WRAPPED] = 1;
			}

			p_rect[2] += 64 - end;
			break;
		}

		x = end;
		p_rect[2] += 64;

		if (!SmackGetFlag(p_frameBuffer, index)) {
			SmackWrite32(p_frameBuffer + SMACK_BUFFER_RECT_X, x);
			break;
		}
	}

	SmackWrite32(p_frameBuffer + SMACK_BUFFER_RECT_INDEX, index);
	return 1;

done:
	state[SMACK_RECT_DONE] = 1;
	return 0;
}
