#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/render/texture_2d.h>

namespace danikk_space_engine
{
	struct FontGlyph
	{
		uint32 codepoint = 0;
		vec4 uv_rect = vec4(0.0f);
		vec2 size_px = vec2(0.0f);
		vec2 bearing_px = vec2(0.0f);
		float advance_px = 0.0f;
	};

	/** @brief A sampled glyph image and its sorted codepoint-to-UV table. */
	class FontAtlas
	{
	public:
		void init(uint32 width, uint32 height, const uint8* pixels, size_t pixel_count, DynamicArray<FontGlyph>&& glyphs);
		void shutdown();
		const FontGlyph* findGlyph(uint32 codepoint) const;
		const render::Texture2D& getTexture() const;

	private:
		render::Texture2D texture; 		/** GPU image holding this atlas's glyph pixels. */
		DynamicArray<FontGlyph> glyphs; 	/** Sorted glyph metadata for codepoint lookup. */
	};

	/** @brief Owns the atlas set used to render a font. */
	class Font
	{
	public:
		void load(const String& font_name);
		void shutdown();
		void addAtlas(FontAtlas&& atlas);
		uint32 getAtlasCount() const;
		const FontAtlas& getAtlas(uint32 index) const;
		bool findGlyph(uint32 codepoint, uint32& atlas_index, const FontGlyph*& glyph) const;

	private:
		DynamicArray<FontAtlas> atlases; 	/** Atlas pages owned by this font. */
	};
}
