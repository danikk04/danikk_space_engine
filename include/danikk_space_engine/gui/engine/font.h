#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_framework/matrix.h>
#include <danikk_space_engine/render/color.h>
#include <danikk_space_engine/render/dynamic_mesh.h>

namespace danikk_space_engine
{

	class TextStyle;
	/** @brief CPU and GPU geometry for one font atlas texture page. */
	struct FontMeshBatch
	{
		uint32 atlas_texture_handle = 0;
		DynamicMesh<DefaultVertex> geometry;
		Mesh mesh;

		FontMeshBatch() = default;
		FontMeshBatch(const FontMeshBatch&) = delete;
		FontMeshBatch& operator=(const FontMeshBatch&) = delete;
		FontMeshBatch(FontMeshBatch&&) noexcept = default;
		FontMeshBatch& operator=(FontMeshBatch&&) noexcept = default;
	};

	/** @brief Reusable text geometry grouped by the font atlas texture used by each glyph. */
	class FontMesh
	{
		DynamicArray<FontMeshBatch> batches;
		friend class Font;
	public:
		/** @brief Clears generated glyph geometry while retaining batches and GPU mesh capacity. */
		void clear();
		/** @brief Returns atlas batches for upload and drawing. */
		DynamicArray<FontMeshBatch>& getBatches() { return batches; }
	};

	class Font
	{
		static constexpr size_t atlas_axis_size = 2048;
		static constexpr size_t atlas_size = atlas_axis_size * atlas_axis_size;
		static constexpr size_t char_axis_size = 128;
		static constexpr size_t char_axis_count = atlas_axis_size / char_axis_size;
		static constexpr size_t char_atlas_count = char_axis_count * char_axis_count;

		struct CharAtlas
		{
			uint32 gl_handle = 0;
		};

		struct RasterizedPage
		{
			danikk_framework::FixedRefMatrix<uint8> atlas;
			uvec2 start_offset;
			uvec2 char_size;
			uvec2 char_offset;
			uvec2 char_code_range;
			uvec2 margin;
			int row_char_count;
		};

		DynamicArray<RasterizedPage> rasterized_pages;
		DynamicArray<CharAtlas> char_atlases;

		void releaseResources();
		void releaseRasterizedPageIfReady(RasterizedPage& page);
		CharAtlas& getCharacterAtlas(uint32 atlas_index);
		vec2 getCharacterAtlasUVScale(uint32 character) const;
		static uvec2 getCharacterPixelSize(const RasterizedPage& page);
		static vec2 getCharacterAtlasUV(uint32 character);
	public:
		Font() = default;

		Font(const Font&) = delete;

		Font(Font&&) = delete;

		void load(const char* name);

		~Font();

		Font& operator=(const Font&) = delete;

		Font& operator=(Font&&) = delete;

		void draw(const String& text, vec2 pos, vec2 size, TextStyle& style);

		void draw(const char* str, size_t str_size, vec2 pos, vec2 size, TextStyle& style);

		void draw(Array<uint32, 2048>& chars, vec2 pos, vec2 size, TextStyle& style);

		/**
		 * @brief Appends one centered line of textured glyph quads to 3D atlas batches.
		 * @param mesh Reusable geometry accumulator; call FontMesh::clear before a new frame.
		 * @param text UTF-8 string whose characters are laid out with fixed-size quads.
		 * @param center Center of the text line in the caller's coordinate space.
		 * @param right Normalized horizontal axis of the text plane.
		 * @param up Normalized vertical axis of the text plane.
		 * @param glyph_size Width and height of each glyph quad in coordinate-space units.
		 * @param char_spacing Additional distance between adjacent glyphs.
		 * Glyphs are grouped by their lazily generated atlas texture, so each texture page can be
		 * uploaded and drawn as one mesh regardless of how many characters use it.
		 */
		void append3DText(FontMesh& mesh, const String& text, const vec3& center,
			const vec3& right, const vec3& up, const vec2& glyph_size, float char_spacing = 0.0f);
	};
}
