#include <glad/glad.h>

#include <danikk_framework/glm.h>

#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/gui/system/font.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/render/color.h>
#include <danikk_space_engine/gui/system/style.h>
#include <danikk_space_engine/gui/system/renderer.h>
#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_space_engine/assets/stb.h>
#include <danikk_space_engine/render/internal/gl_object_manager.h>
#include <danikk_framework/matrix.h>
#include <danikk_framework/dictionary.h>
#include <danikk_framework/config.h>
#include <danikk_framework/string_features.h>
#include <danikk_framework/format.h>

#include <utf8.h>

namespace danikk_space_engine
{

	using namespace danikk_framework;

	static void releaseAtlasTexture(uint32 texture_handle)
	{
		getGlObjectManager().releaseTexture(texture_handle);
	}

	void Font::releaseResources()
	{
		for(RasterizedPage& page : rasterized_pages)
		{
			if(page.atlas.size() != uvec2(0, 0))
			{
				stb::image_free(&page.atlas.at(0, 0));
				page.atlas = FixedRefMatrix<uint8>();
			}
		}
		for(CharAtlas& atlas : char_atlases)
		{
			if(atlas.gl_handle != 0)
			{
				releaseAtlasTexture(atlas.gl_handle);
				atlas.gl_handle = 0;
			}
		}
		rasterized_pages.clear();
		char_atlases.clear();
	}

	/** @brief Releases a decoded PNG after every atlas containing its glyph range exists. */
	void Font::releaseRasterizedPageIfReady(RasterizedPage& page, uint32 first_slot)
	{
		if(page.atlas.size() == uvec2(0, 0) || page.char_code_range.y <= page.char_code_range.x)
		{
			return;
		}

		const uint32 first_atlas_index = first_slot / char_atlas_count;
		const uint32 last_atlas_index = (first_slot + page.char_code_range.y - page.char_code_range.x - 1) / char_atlas_count;
		for(uint32 atlas_index = first_atlas_index; atlas_index <= last_atlas_index; ++atlas_index)
		{
			if(atlas_index >= char_atlases.size() || char_atlases[atlas_index].gl_handle == 0)
			{
				return;
			}
		}

		stb::image_free(&page.atlas.at(0, 0));
		page.atlas = FixedRefMatrix<uint8>();
	}

	/** @brief Builds and returns the cached GPU atlas containing a block of character codes. */
	Font::CharAtlas& Font::getCharacterAtlas(uint32 atlas_index)
	{
		if(char_atlases.size() <= atlas_index)
			char_atlases.resize(static_cast<size_t>(atlas_index) + 1, CharAtlas());
		CharAtlas& char_atlas = char_atlases[atlas_index];
		if(char_atlas.gl_handle != 0) return char_atlas;

		static font_color atlas_buffer[atlas_size];
		for(font_color& pixel : atlas_buffer)
		{
			pixel.r = pixel.g = pixel.b = 255;
			pixel.a = 0;
		}
		const uint32 first_atlas_slot = atlas_index * char_atlas_count;
		const uint32 end_atlas_slot = first_atlas_slot + char_atlas_count;
		FixedRefMatrix<font_color> atlas_bitmap(atlas_buffer, atlas_axis_size, atlas_axis_size);
		uint32 page_slot = 0;
		for(RasterizedPage& page : rasterized_pages)
		{
			const uint32 page_end = page_slot + page.char_code_range.y - page.char_code_range.x;
			const uint32 first_slot = glm::max(page_slot, first_atlas_slot);
			const uint32 end_slot = glm::min(page_end, end_atlas_slot);
			if(first_slot < end_slot && page.atlas.size() != uvec2(0))
			{
				const uvec2 glyph_size = page.char_size;
				const uint32 columns = page.atlas.size().x / glyph_size.x;
				for(uint32 slot = first_slot; slot < end_slot; ++slot)
				{
					const uvec2 source = index2Pos<uvec2>(slot - page_slot, columns) * glyph_size;
					const ivec2 destination = index2Pos<ivec2>(slot % char_atlas_count, char_axis_count) * ivec2(char_axis_size);
					SubMatrix<uint8> glyph(page.atlas, source.x, source.y, glyph_size.x, glyph_size.y);
					for(uint32 y = 0; y < glyph_size.y; ++y)
					{
						for(uint32 x = 0; x < glyph_size.x; ++x)
						{
							atlas_bitmap.at(destination.x + x, destination.y + y) = glyph[uvec2(x, y)];
						}
					}
				}
			}
			page_slot = page_end;
		}

		char_atlas.gl_handle = getGlObjectManager().acquireTexture();
		glBindTexture(GL_TEXTURE_2D, char_atlas.gl_handle);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, atlas_axis_size, atlas_axis_size,
			0, GL_RGBA, GL_UNSIGNED_BYTE, atlas_buffer);
		page_slot = 0;
		for(RasterizedPage& page : rasterized_pages)
		{
			releaseRasterizedPageIfReady(page, page_slot);
			page_slot += page.char_code_range.y - page.char_code_range.x;
		}
		return char_atlas;
	}

	uint32 Font::getCharacterSlot(uint32 character) const
	{
		uint32 slot = 0;
		for(const RasterizedPage& page : rasterized_pages)
		{
			if(inRange(page.char_code_range, character))
			{
				return slot + character - page.char_code_range.x;
			}
			slot += page.char_code_range.y - page.char_code_range.x;
		}
		return UINT32_MAX;
	}

	/** @brief Returns the UV origin for a packed glyph slot. */
	vec2 Font::getCharacterAtlasUV(uint32 slot)
	{
		const uint32 atlas_character_index = slot % char_atlas_count;
		return vec2(static_cast<float>(atlas_character_index % char_axis_count),
			static_cast<float>(atlas_character_index / char_axis_count))
			* (static_cast<float>(char_axis_size) / static_cast<float>(atlas_axis_size))
			+ vec2(0.5f / static_cast<float>(atlas_axis_size));
	}

	/** @brief Returns one glyph's unscaled pixel dimensions as atlas UV scale. */
	vec2 Font::getCharacterAtlasUVScale(uint32 character) const
	{
		for(const RasterizedPage& page : rasterized_pages)
		{
			if(inRange(page.char_code_range, character))
			{
				return vec2(page.char_size - uvec2(1)) / static_cast<float>(atlas_axis_size);
			}
		}
		return vec2(char_axis_size / static_cast<float>(atlas_axis_size));
	}

	void Font::load(const char* name)
	{
		releaseResources();
		DynamicArray<RasterizedPage>& pages = rasterized_pages;

		DataLoader& data_loader = getDataLoader();
		String& asset_path = data_loader.getPath();
		asset_path.clear();
		asset_path << "fonts/" << name << ".rfmd";
		if(!data_loader.loadData())
		{
			formatFatalError("Cant load font metadata %", asset_path);
		}
		DynamicInlineStringDictionary<uint16> font_settings;
		MemoryBuffer& data_buffer = data_loader.getDataBuffer();
		data_buffer.reserve(1);
		data_buffer.write("\0", 1);
		inlineParseConfig(font_settings, data_buffer.data());

		String pages_str = font_settings.get<String>("default.pages");
		DynamicArray<String> page_names = splitStringToArray(pages_str, ';');
		for(const String& page_name : page_names)
		{
			RasterizedPage& page = pages.pushCtor();
			String page_key;

			format(page_key, "%.char_code_range", page_name);
			page_key = font_settings.get<String>(page_key);
			page.char_code_range = danikk_framework::ivec2_from_string(page_key, ' ');

			format(page_key, "%.char_size", page_name);
			page_key = font_settings.get<String>(page_key);
			const ivec2 char_size = danikk_framework::ivec2_from_string(page_key, ' ');
			if(char_size.x <= 0 || char_size.y <= 0 || char_size.x > static_cast<int>(char_axis_size)
				|| char_size.y > static_cast<int>(char_axis_size) || page.char_code_range.y <= page.char_code_range.x)
			{
				formatFatalError("Invalid glyph metadata for font page %", page_name);
			}
			page.char_size = uvec2(char_size);

			int channels = 0;
			int width = 0;
			int height = 0;
			asset_path.clear();
			asset_path << "fonts/" << name << '/' << page_name << ".png";
			if(!data_loader.loadData())
			{
				formatFatalError("Cant load font page %", asset_path);
			}
			char* atlas_data = (char*)stb::load_from_memory(
				(uint8*)data_buffer.data(), data_buffer.size(), &width, &height, &channels, 0);
			if(atlas_data == nullptr || channels != 1 || width <= 0 || height <= 0
				|| width % char_size.x != 0 || height % char_size.y != 0
				|| static_cast<uint64>(width / char_size.x) * (height / char_size.y) < page.char_code_range.y - page.char_code_range.x)
			{
				stb::image_free(atlas_data);
				formatFatalError("Invalid glyph grid for font page %", page_name);
			}
			page.atlas = FixedRefMatrix<uint8>((uint8*)atlas_data, width, height);
		}
	}

	Font::~Font()
	{
		releaseResources();
	}

	uint32 Font::getGUIAtlasTexture()
	{
		return getCharacterAtlas(0).gl_handle;
	}

	void Font::appendGUIText(GUIRenderer& renderer, const String& text, vec2 pos, vec2 size, const TextStyle& style)
	{
		if(text.empty() || size.x <= 0.0f || size.y <= 0.0f || style.max_char_count == 0)
		{
			return;
		}
		Array<uint32, 2048> chars;
		const char* current = text.data();
		const char* end = current + text.size();
		const size_t max_count = glm::min(chars.capacity(), static_cast<size_t>(style.max_char_count));
		while(current < end && chars.size() < max_count)
		{
			chars.push(utf8::next(current, end));
		}

		const vec2 glyph_size(style.char_width_px, style.char_height_px);
		const float advance = glyph_size.x + style.char_spacing_px;
		vec2 line_origin = pos;
		if(style.anchor == TextAnchor::center)
		{
			const float text_width = glyph_size.x + (chars.size() - 1) * advance;
			line_origin += (size - vec2(text_width, glyph_size.y)) * 0.5f;
		}
		vec2 pen = line_origin;
		uint32 alternate_texture = 0;
		const bool is_base_font = this == &getStaticAssetCollection().base_font;
		for(uint32 character : chars)
		{
			if(character == '\n' && style.anchor == TextAnchor::multiline)
			{
				pen.x = line_origin.x;
				pen.y += glyph_size.y;
				continue;
			}
			const uint32 slot = getCharacterSlot(character);
			if(character != ' ' && slot != UINT32_MAX)
			{
				const uint32 atlas_index = slot / char_atlas_count;
				const uint32 texture = is_base_font && atlas_index == 0 ? 0 : getCharacterAtlas(atlas_index).gl_handle;
				if(texture != alternate_texture)
				{
					renderer.flush(alternate_texture);
					alternate_texture = texture;
				}
				const vec2 uv = getCharacterAtlasUV(slot);
				const vec2 uv_end = uv + getCharacterAtlasUVScale(character);
				renderer.append(pen, glyph_size, vec4(uv, uv_end), style.color);
			}
			pen.x += advance;
		}
		if(alternate_texture != 0)
		{
			renderer.flush(alternate_texture);
		}
	}

	/** @copydoc FontMesh::clear */
	void FontMesh::clear()
	{
		for(FontMeshBatch& batch : batches) batch.geometry.clear();
	}

	/** @brief Appends centered, camera-oriented glyph quads and groups them by atlas handle. */
	void Font::append3DText(FontMesh& mesh, const String& text, const vec3& center,
		const vec3& right_axis, const vec3& up_axis, const vec2& glyph_size, float char_spacing)
	{
		Array<uint32, 2048> characters;
		const char* current = text.data();
		const char* end = current + text.size();
		while(current < end && characters.size() < characters.capacity())
			characters.push(utf8::next(current, end));
		if(characters.size() == 0) return;

		const vec3 right = glm::normalize(right_axis);
		const vec3 up = glm::normalize(up_axis);
		const vec3 normal = glm::normalize(glm::cross(right, up));
		const float advance = glyph_size.x + char_spacing;
		const float text_width = glyph_size.x + (characters.size() - 1) * advance;
		const vec3 line_start = center - right * (text_width * 0.5f) - up * (glyph_size.y * 0.5f);

		for(uint32 character_index = 0; character_index < characters.size(); ++character_index)
		{
			const uint32 character = characters[character_index];
			const uint32 slot = getCharacterSlot(character);
			if(character != ' ' && slot != UINT32_MAX)
			{
				const uint32 atlas_index = slot / char_atlas_count;
				const CharAtlas& atlas = getCharacterAtlas(atlas_index);
				FontMeshBatch* batch = nullptr;
				for(FontMeshBatch& candidate : mesh.batches)
					if(candidate.atlas_texture_handle == atlas.gl_handle)
					{
						batch = &candidate;
						break;
					}
				if(batch == nullptr)
				{
					batch = &mesh.batches.pushCtor();
					batch->atlas_texture_handle = atlas.gl_handle;
				}

				const vec2 atlas_uv = getCharacterAtlasUV(slot);
				const vec2 atlas_uv_end = atlas_uv + getCharacterAtlasUVScale(character);
				const vec3 bottom_left = line_start + right * (character_index * advance);
				const vec3 bottom_right = bottom_left + right * glyph_size.x;
				const vec3 top_left = bottom_left + up * glyph_size.y;
				const vec3 top_right = bottom_right + up * glyph_size.y;
			const DefaultVertex quad[] = {
					DefaultVertex(bottom_left, normal, vec2(atlas_uv.x, atlas_uv_end.y)),
					DefaultVertex(bottom_right, normal, atlas_uv_end),
					DefaultVertex(top_right, normal, vec2(atlas_uv_end.x, atlas_uv.y)),
					DefaultVertex(top_left, normal, atlas_uv)};
				batch->geometry.addQuad(quad);
			}
		}
	}
}
