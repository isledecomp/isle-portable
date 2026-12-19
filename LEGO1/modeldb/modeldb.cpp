#include "modeldb.h"

#include <assert.h>
#include <stdlib.h>

DECOMP_SIZE_ASSERT(ModelDbWorld, 0x18)
DECOMP_SIZE_ASSERT(ModelDbPart, 0x18)
DECOMP_SIZE_ASSERT(ModelDbModel, 0x38)
DECOMP_SIZE_ASSERT(ModelDbPartList, 0x1c)
DECOMP_SIZE_ASSERT(ModelDbPartListCursor, 0x10)

// FUNCTION: LEGO1 0x10027690
// FUNCTION: BETA10 0x100e5620
void ModelDbModel::Free()
{
	delete[] m_modelName;
	delete[] m_presenterName;
}

// FUNCTION: BETA10 0x100e566b
void ModelDbModel::Dump(FILE* p_file)
{
	fprintf(p_file, "%s\n", m_modelName);
	fprintf(p_file, "%d\n", m_modelDataLength);
	fprintf(p_file, "%d\n", m_modelDataOffset);
	fprintf(p_file, "%s\n", m_presenterName);
	fprintf(p_file, "%4.4f, %4.4f, %4.4f\n", m_location[0], m_location[1], m_location[2]);
	fprintf(p_file, "%4.4f, %4.4f, %4.4f\n", m_direction[0], m_direction[1], m_direction[2]);
	fprintf(p_file, "%4.4f, %4.4f, %4.4f\n", m_up[0], m_up[1], m_up[2]);
	fprintf(p_file, "%d\n", m_visible);
}

// FUNCTION: BETA10 0x100e579b
MxResult ModelDbModel::Write(FILE* p_file)
{
	MxU32 len;

	len = strlen(m_modelName) + 1;
	if (fwrite(&len, sizeof(MxU32), 1, p_file) != 1) {
		return FAILURE;
	}
	if (fwrite(m_modelName, len, 1, p_file) != 1) {
		return FAILURE;
	}

	if (fwrite(&m_modelDataLength, sizeof(MxU32), 1, p_file) != 1) {
		return FAILURE;
	}
	if (fwrite(&m_modelDataOffset, sizeof(MxU32), 1, p_file) != 1) {
		return FAILURE;
	}

	len = strlen(m_presenterName) + 1;
	if (fwrite(&len, sizeof(MxU32), 1, p_file) != 1) {
		return FAILURE;
	}
	if (fwrite(m_presenterName, len, 1, p_file) != 1) {
		return FAILURE;
	}

	if (fwrite(&m_location, sizeof(float), 3, p_file) != 3) {
		return FAILURE;
	}
	if (fwrite(&m_direction, sizeof(float), 3, p_file) != 3) {
		return FAILURE;
	}
	if (fwrite(&m_up, sizeof(float), 3, p_file) != 3) {
		return FAILURE;
	}
	if (fwrite(&m_visible, sizeof(MxU8), 1, p_file) != 1) {
		return FAILURE;
	}

	return SUCCESS;
}

// FUNCTION: LEGO1 0x100276b0
MxResult ModelDbModel::Read(SDL_IOStream* p_file)
{
	MxU32 len;

	if (SDL_ReadIO(p_file, &len, sizeof(MxU32)) != sizeof(MxU32)) {
		return FAILURE;
	}

	m_modelName = new char[((len + 3) & ~3u)];
	if (SDL_ReadIO(p_file, m_modelName, len) != len) {
		return FAILURE;
	}

	if (SDL_ReadIO(p_file, &m_modelDataLength, sizeof(MxU32)) != sizeof(MxU32)) {
		return FAILURE;
	}
	if (SDL_ReadIO(p_file, &m_modelDataOffset, sizeof(MxU32)) != sizeof(MxU32)) {
		return FAILURE;
	}
	if (SDL_ReadIO(p_file, &len, sizeof(len)) != sizeof(len)) {
		return FAILURE;
	}

	m_presenterName = new char[((len + 3) & ~3u)];
	if (SDL_ReadIO(p_file, m_presenterName, len) != len) {
		return FAILURE;
	}

	if (SDL_ReadIO(p_file, m_location, 3 * sizeof(float)) != 3 * sizeof(float)) {
		return FAILURE;
	}
	if (SDL_ReadIO(p_file, m_direction, 3 * sizeof(float)) != 3 * sizeof(float)) {
		return FAILURE;
	}
	if (SDL_ReadIO(p_file, m_up, 3 * sizeof(float)) != 3 * sizeof(float)) {
		return FAILURE;
	}
	if (SDL_ReadIO(p_file, &m_visible, sizeof(MxU8)) != sizeof(MxU8)) {
		return FAILURE;
	}

	return SUCCESS;
}

// FUNCTION: BETA10 0x100e5bfe
void ModelDbPart::Dump(FILE* p_file)
{
	fprintf(p_file, "%s\n", m_roiName.GetData());
	fprintf(p_file, "%d\n", m_partDataLength);
	fprintf(p_file, "%d\n", m_partDataOffset);
}

// FUNCTION: BETA10 0x100e5c60
MxResult ModelDbPart::Write(FILE* p_file)
{
	MxU32 len;

	len = strlen(m_roiName.GetData()) + 1;
	if (fwrite(&len, sizeof(MxU32), 1, p_file) != 1) {
		return FAILURE;
	}
	if (fwrite(m_roiName.GetData(), len, 1, p_file) != 1) {
		return FAILURE;
	}

	if (fwrite(&m_partDataLength, sizeof(undefined4), 1, p_file) != 1) {
		return FAILURE;
	}
	if (fwrite(&m_partDataOffset, sizeof(undefined4), 1, p_file) != 1) {
		return FAILURE;
	}

	return SUCCESS;
}

// FUNCTION: LEGO1 0x10027850
MxResult ModelDbPart::Read(SDL_IOStream* p_file)
{
	MxU32 len;

	if (SDL_ReadIO(p_file, &len, sizeof(MxU32)) != sizeof(MxU32)) {
		return FAILURE;
	}

	char* buff = new char[len];

	if (SDL_ReadIO(p_file, buff, len) != len) {
		return FAILURE;
	}

	m_roiName = buff;
	delete[] buff;

	if (SDL_ReadIO(p_file, &m_partDataLength, sizeof(undefined4)) != sizeof(undefined4)) {
		return FAILURE;
	}
	if (SDL_ReadIO(p_file, &m_partDataOffset, sizeof(undefined4)) != sizeof(undefined4)) {
		return FAILURE;
	}

	return SUCCESS;
}

// FUNCTION: LEGO1 0x10027910
MxResult ReadModelDbWorlds(SDL_IOStream* dbf, ModelDbWorld*& newworld, MxS32& p_numWorlds)
{
	assert(dbf);
#ifdef BETA10
	assert(newworld);
#endif

	newworld = NULL;
	p_numWorlds = 0;

	MxS32 numWorlds;
	if (SDL_ReadIO(dbf, &numWorlds, sizeof(numWorlds)) != sizeof(numWorlds)) {
		return FAILURE;
	}

	ModelDbWorld* world = new ModelDbWorld[numWorlds];
	assert(world);

	MxS32 worldNameLen, numParts, ii, j;

	for (ii = 0; ii < numWorlds; ii++) {
		if (SDL_ReadIO(dbf, &worldNameLen, sizeof(MxS32)) != sizeof(MxS32)) {
			return FAILURE;
		}

		world[ii].m_worldName = new char[worldNameLen];
		assert(world[ii].m_worldName);

		if (SDL_ReadIO(dbf, world[ii].m_worldName, worldNameLen) != worldNameLen) {
			return FAILURE;
		}

		if (SDL_ReadIO(dbf, &numParts, sizeof(MxS32)) != sizeof(MxS32)) {
			return FAILURE;
		}

		world[ii].m_partlist = new ModelDbPartList();
		assert(world[ii].m_partlist);

		for (j = 0; j < numParts; j++) {
			ModelDbPart* part = new ModelDbPart();
			assert(part);

			if (part->Read(dbf) != SUCCESS) {
				return FAILURE;
			}

			world[ii].m_partlist->Append(part);
		}

		if (SDL_ReadIO(dbf, &world[ii].m_numModels, sizeof(MxS32)) != sizeof(MxS32)) {
			return FAILURE;
		}

		world[ii].m_modarr = new ModelDbModel[world[ii].m_numModels];
		assert(world[ii].m_modarr);

		for (j = 0; j < world[ii].m_numModels; j++) {
			if (world[ii].m_modarr[j].Read(dbf) != SUCCESS) {
				return FAILURE;
			}
		}
	}

	newworld = world;
	p_numWorlds = numWorlds;
	return SUCCESS;
}

// FUNCTION: LEGO1 0x10028080
// FUNCTION: BETA10 0x100e6431
void FreeModelDbWorlds(ModelDbWorld*& p_worlds, MxS32 p_numWorlds)
{
	ModelDbWorld* worlds = p_worlds;

	for (MxS32 i = 0; i < p_numWorlds; i++) {
		delete[] worlds[i].m_worldName;

		ModelDbPartListCursor cursor(worlds[i].m_partlist);
		ModelDbPart* part;

		while (cursor.Next(part)) {
			delete part;
		}

		delete worlds[i].m_partlist;

		ModelDbModel* models = worlds[i].m_modarr;
		for (MxS32 j = 0; j < worlds[i].m_numModels; j++) {
			models[j].Free();
		}

		delete[] worlds[i].m_modarr;
	}

	delete[] p_worlds;
	p_worlds = NULL;
}
