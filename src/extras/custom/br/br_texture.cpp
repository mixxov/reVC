#include "br_texture.h"
#include "br_btx.h"
#include "br_catalog.h"
#include "br_log.h"

#if defined(BR_ASSETS) && defined(RW_GL3)

namespace br {

static RwTextureCallBackRead previousReader;

// Upload statistics. The first few uploads are logged individually so the
// start-up log shows that the BTX pipeline really works; afterwards only
// the counters are reported.
static unsigned uploadedTextures = 0;
static unsigned failedTextures = 0;

static bool Upload(RwRaster *ras, const uint8_t *data, const BtxInfo &info)
{
	using rw::gl3::Gl3Raster;
	Gl3Raster *native = GETGL3RASTEREXT(ras);
	const bool compressed = info.codec == BtxCodec::Astc || info.codec == BtxCodec::Etc1;
	const bool alpha = info.codec == BtxCodec::Rgba8 || info.codec == BtxCodec::Rgba4 || info.codec == BtxCodec::Astc;
	const GLenum format = alpha ? GL_RGBA : GL_RGB;
	const GLenum type = info.codec == BtxCodec::Rgb565Rev ? GL_UNSIGNED_SHORT_5_6_5 :
	                    info.codec == BtxCodec::Rgba4 ? GL_UNSIGNED_SHORT_4_4_4_4 : GL_UNSIGNED_BYTE;

	// Use librw's binding cache. Restore the previous texture and unpack state
	// even if the driver rejects a format or runs out of texture memory.
	GLint alignment = 4;
	glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	const GLuint prev = rw::gl3::bindTexture(native->texid);
	const GLenum before = glGetError();
	if (before != GL_NO_ERROR)
		BRLOG("GL state before texture upload: 0x%x", before);
	std::vector<uint16_t> converted;
	for (uint32_t i = 0; i < info.mipLevels; ++i) {
		const BtxLevel &level = info.levels[i];
		const void *pixels = data + level.offset;
		if (compressed) {
			glCompressedTexImage2D(GL_TEXTURE_2D, i, info.glInternalFormat,
			                       level.width, level.height, 0, level.bytes, pixels);
		} else {
			// GL_UNSIGNED_SHORT_5_6_5_REV is unavailable in GLES.
			if (info.codec == BtxCodec::Rgb565Rev) {
				converted.resize(level.bytes / 2);
				for (size_t j = 0; j < converted.size(); ++j) {
					uint16_t v;
					memcpy(&v, data + level.offset + j * 2, 2);
					converted[j] = (v << 11) | (v & 0x07e0) | (v >> 11);
				}
				pixels = converted.data();
			}
			glTexImage2D(GL_TEXTURE_2D, i, info.glInternalFormat, level.width, level.height,
			             0, format, type, pixels);
		}
	}
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, info.mipLevels - 1);
	const GLenum error = glGetError();
	rw::gl3::bindTexture(prev);
	glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
	if (error != GL_NO_ERROR) {
		BRLOG("GL upload failed: format=0x%x error=0x%x", info.glInternalFormat, error);
		return false;
	}
	native->internalFormat = info.glInternalFormat;
	native->format = format;
	native->type = type;
	native->isCompressed = compressed;
	native->numLevels = info.mipLevels;
	native->hasAlpha = alpha;
	return true;
}

RwTexture *LoadBtxAsTexture(const char *name)
{
	if (!name || !*name)
		return nullptr;
	std::string stem(name);
	if (stem.size() > 4 && ZipNormalizeName(name).compare(stem.size() - 4, 4, ".btx") == 0)
		stem.resize(stem.size() - 4);
	std::vector<uint8_t> raw;
		if(!GetCatalog().Read((stem + ".btx").c_str(), raw)) {
			// Only the counter is kept: the missing names are logged once
			// in the summary, and a line per texture floods logcat on the
			// phone until it drops every line of the engine.
			failedTextures++;
			return nullptr;
		}
	BtxInfo info;
	if (!ParseBtxHeader(raw.data(), raw.size(), &info)) {
		BRLOG("%s: invalid or unsupported BTX", name);
		return nullptr;
	}

	const int flags = rwRASTERTYPETEXTURE | rwRASTERFORMAT8888 |
	                  (info.mipLevels > 1 ? rwRASTERFORMATMIPMAP : 0);
	RwRaster *ras = RwRasterCreate(info.width, info.height, 32, flags);
	if (!ras)
		return nullptr;
	if (!Upload(ras, raw.data(), info)) {
		RwRasterDestroy(ras);
		return nullptr;
	}
	RwTexture *tex = RwTextureCreate(ras);
	if (!tex) {
		RwRasterDestroy(ras);
		return nullptr;
	}
	RwTextureSetName(tex, stem.substr(0, 31).c_str());
	RwTextureSetFilterMode(tex, info.mipLevels > 1 ? rwFILTERLINEARMIPLINEAR : rwFILTERLINEAR);
	uploadedTextures++;
#ifdef DEBUG
	if (uploadedTextures <= 24)
		BRLOG("%s: GL=0x%x %ux%u mips=%u block=%ux%u uploaded", name, info.glInternalFormat,
		      info.width, info.height, info.mipLevels, info.astcBlockX, info.astcBlockY);
#endif
	return tex;
}

bool GetBtxSize(const char *name, int &width, int &height)
{
	width = height = 0;
	if (!name || !*name)
		return false;
	std::string stem(name);
	if (stem.size() > 4 && ZipNormalizeName(name).compare(stem.size() - 4, 4, ".btx") == 0)
		stem.resize(stem.size() - 4);
	std::vector<uint8_t> raw;
	if (!GetCatalog().Read((stem + ".btx").c_str(), raw))
		return false;
	BtxInfo info;
	if (!ParseBtxHeader(raw.data(), raw.size(), &info))
		return false;
	width = info.width;
	height = info.height;
	return true;
}

static RwTexture *ReadTexture(const char *name, const char *mask)
{
	if (RwTexture *tex = LoadBtxAsTexture(name))
		return tex;
	return previousReader ? previousReader(name, mask) : nullptr;
}

void InstallTextureReader()
{
	if (GetCatalog().ArchiveCount() && rw::Texture::readCB != ReadTexture) {
		previousReader = rw::Texture::readCB;
		rw::Texture::readCB = ReadTexture;
		BRLOG("reader active, GL=%s", (const char *)glGetString(GL_VERSION));
	}
}

void LogTextureStats()
{
	BRLOG("textures: %u uploaded, %u not found", uploadedTextures, failedTextures);
}

void RestoreTextureReader()
{
	if (rw::Texture::readCB == ReadTexture)
		rw::Texture::readCB = previousReader;
	previousReader = nullptr;
}

void DebugLoadFirstTexture()
{
#ifdef DEBUG
	if (!GetCatalog().ArchiveCount())
		return;
	const char *names[] = {"radar00.btx", "fersup_badge.btx", "T_pr_wrcarw_a.btx",
	                       "celica_eng.btx", "br_server_select_bg.btx"};
	for (const char *name : names) {
		RwTexture *tex = LoadBtxAsTexture(name);
		BRLOG("probe %s: %s", name, tex ? "OK" : "FAILED");
		if (tex)
			RwTextureDestroy(tex);
	}
#endif
}

} // namespace br
#endif

