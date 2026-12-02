#include <glad/glad.h>

#include <danikk_framework/glm.h>

#include <danikk_space_engine/app/runtime.h>
#include <danikk_space_engine/gui/engine/font.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/render/color.h>
#include <danikk_space_engine/gui/engine/style.h>
#include <danikk_space_engine/assets/internal/data_manager.h>
#include <danikk_space_engine/gui/engine/internal/font.h>
#include <danikk_space_engine/assets/internal/stb.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/render/shader_layouts.h>
#include <danikk_space_engine/render/internal/gl_object_manager.h>
#include <danikk_space_engine/render/internal/glexec.h>
#include <danikk_space_engine/render/matrix/pos.h>
#include <danikk_space_engine/render/matrix/uv.h>
#include <danikk_framework/matrix.h>
#include <danikk_framework/dictionary.h>
#include <danikk_framework/config.h>
#include <danikk_framework/string_features.h>
#include <danikk_framework/format.h>

#include <utf8.h>

namespace danikk_space_engine
{

	using namespace internal;
	using namespace danikk_framework;

	static font_color atlas_buffer[FontData::atlas_size];
	static constexpr bool draw_atlas = false;

	static void releaseAtlasTexture(uint32 texture_handle)
	{
		glexec(danikk_space_engine::internal::glDeletetexture(texture_handle);)
	}

	static void releaseFontData(FontData& data)
	{
		for(FontData::rasterized_page& page : data.rasterized_pages)
		{
			if(page.atlas.size() != uvec2(0, 0))
			{
				stb::image_free(&page.atlas.at(0, 0));
				page.atlas = FixedRefMatrix<uint8>();
			}
		}
		for(FontData::CharAtlas& atlas : data.char_atlases)
		{
			if(atlas.gl_handle != 0)
			{
				releaseAtlasTexture(atlas.gl_handle);
				atlas.gl_handle = 0;
			}
		}
		data.rasterized_pages.clear();
		data.char_atlases.clear();
	}

	/** @brief Releases a decoded PNG after every atlas containing its glyph range exists. */
	static void releaseRasterizedPageIfReady(FontData& data, FontData::rasterized_page& page)
	{
		if(page.atlas.size() == uvec2(0, 0) || page.char_code_range.y <= page.char_code_range.x)
		{
			return;
		}

		const uint32 first_atlas_index = page.char_code_range.x / FontData::char_atlas_count;
		const uint32 last_atlas_index = (page.char_code_range.y - 1) / FontData::char_atlas_count;
		for(uint32 atlas_index = first_atlas_index; atlas_index <= last_atlas_index; ++atlas_index)
		{
			if(atlas_index >= data.char_atlases.size() || data.char_atlases[atlas_index].gl_handle == 0)
			{
				return;
			}
		}

		stb::image_free(&page.atlas.at(0, 0));
		page.atlas = FixedRefMatrix<uint8>();
	}

	/** @brief Returns the rasterized glyph dimensions inside one source cell. */
	static uvec2 getCharacterPixelSize(const FontData::rasterized_page& page)
	{
		assert(page.margin.x * 2 < page.char_size.x && page.margin.y * 2 < page.char_size.y);
		return page.char_size - page.margin * 2u;
	}

	/** @brief Builds and returns the cached GPU atlas containing a block of character codes. */
	static FontData::CharAtlas& getCharacterAtlas(FontData& data, uint32 atlas_index)
	{
		if(data.char_atlases.size() <= atlas_index)
			data.char_atlases.resize(static_cast<size_t>(atlas_index) + 1, FontData::CharAtlas());
		FontData::CharAtlas& char_atlas = data.char_atlases[atlas_index];
		if(char_atlas.gl_handle != 0) return char_atlas;

		for(font_color& pixel : atlas_buffer)
		{
			pixel.r = pixel.g = pixel.b = 255;
			pixel.a = 0;
		}
		const uint32 first_character = atlas_index * FontData::char_atlas_count;
		const uint32 character_end = first_character + FontData::char_atlas_count;
		FixedRefMatrix<font_color> atlas_bitmap(
			reinterpret_cast<font_color*>(atlas_buffer), FontData::atlas_axis_size, FontData::atlas_axis_size);
		for(uint32 current_character = first_character; current_character < character_end; ++current_character)
		{
			FontData::rasterized_page* page = nullptr;
			for(FontData::rasterized_page& current_page : data.rasterized_pages)
				if(inRange(current_page.char_code_range, current_character))
				{
					page = &current_page;
					break;
				}
			if(page == nullptr) continue;

			const int character_index = current_character - page->char_code_range.x;
			assert(static_cast<uint>(character_index)
				< (page->char_code_range.y - page->char_code_range.x));
			ivec2 source_position = index2Pos<ivec2>(character_index, page->row_char_count);
			source_position *= page->char_offset;
			source_position += page->start_offset;
			const ivec2 atlas_position = FontData::charToAtlasPos(current_character);
			const uvec2 character_pixel_size = getCharacterPixelSize(*page);
			assert(character_pixel_size.x <= FontData::char_axis_size && character_pixel_size.y <= FontData::char_axis_size);
			SubMatrix<uint8> page_subbitmap(page->atlas, source_position.x + page->margin.x,
				source_position.y + page->margin.y, character_pixel_size.x, character_pixel_size.y);
			for(uint32 y = 0; y < character_pixel_size.y; ++y)
			{
				for(uint32 x = 0; x < character_pixel_size.x; ++x)
				{
					atlas_bitmap.at(atlas_position.x + x, atlas_position.y + y) = page_subbitmap[uvec2(x, y)];
				}
			}
		}

		char_atlas.gl_handle = danikk_space_engine::internal::glGenTexture();
		glBindTexture(GL_TEXTURE_2D, char_atlas.gl_handle);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, FontData::atlas_axis_size, FontData::atlas_axis_size,
			0, GL_RGBA, GL_UNSIGNED_BYTE, atlas_buffer);
		for(FontData::rasterized_page& page : data.rasterized_pages)
		{
			releaseRasterizedPageIfReady(data, page);
		}
		return char_atlas;
	}

	/** @brief Returns the atlas UV origin for one character code. */
	static vec2 getCharacterAtlasUV(uint32 character)
	{
		const uint32 atlas_character_index = character % FontData::char_atlas_count;
		return vec2(static_cast<float>(atlas_character_index % FontData::char_axis_count),
			static_cast<float>(atlas_character_index / FontData::char_axis_count))
			* (static_cast<float>(FontData::char_axis_size) / static_cast<float>(FontData::atlas_axis_size))
			+ vec2(0.5f / static_cast<float>(FontData::atlas_axis_size));
	}

	/** @brief Returns one glyph's unscaled pixel dimensions as atlas UV scale. */
	static vec2 getCharacterAtlasUVScale(const FontData& data, uint32 character)
	{
		for(const FontData::rasterized_page& page : data.rasterized_pages)
		{
			if(inRange(page.char_code_range, character))
			{
				const uvec2 pixel_size = getCharacterPixelSize(page);
				return vec2(pixel_size - uvec2(1)) / static_cast<float>(FontData::atlas_axis_size);
			}
		}
		return vec2(FontData::char_axis_size / static_cast<float>(FontData::atlas_axis_size));
	}

	void Font::load(const char* name)
	{
		releaseFontData(data);
		DynamicArray<FontData::rasterized_page>& pages = data.rasterized_pages;

		danikk_space_engine::internal::loadDataToBuffer("fonts", name, "rfmd", true);
		DynamicInlineStringDictionary<uint16> font_settings;
		danikk_space_engine::internal::asset_load_buffer.reserve(1);
		danikk_space_engine::internal::asset_load_buffer.write("\0", 1);
		inlineParseConfig(font_settings, (char*)danikk_space_engine::internal::asset_load_buffer.data());

		String pages_str = font_settings.get<String>("default.pages");
		DynamicArray<String> page_names = splitStringToArray(pages_str, ';');
		for(const String& page_name : page_names)
		{
			FontData::rasterized_page& page = pages.pushCtor();
			String page_key;

			format(page_key, "%.start_offset", page_name);
			page_key = font_settings.get<String>(page_key);
			page.start_offset = danikk_framework::ivec2_from_string(page_key, ' ');

			format(page_key, "%.char_code_range", page_name);
			page_key = font_settings.get<String>(page_key);
			page.char_code_range = danikk_framework::ivec2_from_string(page_key, ' ');

			format(page_key, "%.char_size", page_name);
			page_key = font_settings.get<String>(page_key);
			page.char_size = danikk_framework::ivec2_from_string(page_key, ' ');

			format(page_key, "%.char_offset", page_name);
			page_key = font_settings.get<String>(page_key);
			page.char_offset = danikk_framework::ivec2_from_string(page_key, ' ');

			format(page_key, "%.margin", page_name);
			page_key = font_settings.get<String>(page_key);
			if(page_key.contains('%'))
			{
				page_key.cutChars('%');
				const float margin_ratio = parseNumber<float>(page_key) * 0.01f;
				page.margin = (ivec2)((vec2)page.char_size * margin_ratio);
			}
			else
			{
				page.margin = danikk_framework::ivec2_from_string(page_key, ' ');
			}

			format(page_key, "%.row_char_count", page_name);
			page.row_char_count = font_settings.get<int>(page_key);

			int channels = 0;
			int width = 0;
			int height = 0;
			danikk_space_engine::internal::loadDataToBuffer("fonts", name, page_name.c_string(), "png", true);
			char* atlas_data = (char*)stb::load_from_memory(
				(uint8*)danikk_space_engine::internal::asset_load_buffer.data(), danikk_space_engine::internal::asset_load_buffer.size(), &width, &height, &channels, 0);
			assert(channels == 1);
			page.atlas = FixedRefMatrix<uint8>((uint8*)atlas_data, width, height);
			assert(page.atlas.size() != uvec2(0, 0));
		}
	}

	Font::~Font()
	{
		releaseFontData(data);
	}

	void Font::draw(const String& text, vec2 pos, vec2 size, TextStyle& style)
	{
		draw(text.data(), text.size(), pos, size, style);
	}

	void Font::draw(const char* str, size_t str_size, vec2 pos, vec2 size, TextStyle& style)
	{
		Array<uint32, 2048> chars;
		uint32 char_counter = 0;
		const char* end = str + str_size;
		for(const char* current = str; current < end;)
		{
			if(char_counter == style.max_char_count)
			{
				break;
			}
			chars.push(utf8::next(current, end));
			char_counter++;
		}
		draw(chars, pos, size, style);
	}

	void Font::draw(Array<uint32, 2048>& chars, vec2 pos, vec2 size, TextStyle& style)
	{
		FontData& data = this->data;
		const vec2 char_size(style.absolute_char_width, style.absolute_char_height);
		vec2 draw_start;
		switch(style.anchor)
		{
			case TextAnchor::none: logWarning("style.anchor == TextAnchor::none");
			case TextAnchor::multiline:
				draw_start = pos + vec2(0.0f, size.y - char_size.y);
				break;
			case TextAnchor::center:
			{
				vec2 text_size = char_size;
				text_size.x *= chars.size();
				draw_start = pos + (size - text_size) / vec2(2.0f);
				break;
			}
		}

		uint32 line_char_counter = 0;
		uint32 line_counter = 0;
		for(uint32* current = chars.begin(); current < chars.end(); current++)
		{
			const uint32 character = *current;
			if(character == '\n' && style.anchor == TextAnchor::multiline)
			{
				line_char_counter = 0;
				line_counter++;
				continue;
			}

			const uint32 atlas_index = character / FontData::char_atlas_count;
			FontData::CharAtlas& char_atlas = getCharacterAtlas(data, atlas_index);
			if(character != ' ')
			{
				const vec2 char_atlas_pos = getCharacterAtlasUV(character);
				const vec2 char_pos(
					draw_start.x + line_char_counter * (char_size.x + style.char_interval),
					draw_start.y - line_counter * char_size.y);

				mat4 pos_matrix;
				uv_matrix uv_matrix;
				if constexpr (draw_atlas)
				{
					pos_matrix = create_pos_matrix(vec2(0, 0), vec2(1, 1), 0);
					uv_matrix = create_uv_matrix(0, 0, 1);
				}
				else
				{
					pos_matrix = create_pos_matrix(char_pos, char_size, 0);
					const vec2 uv_scale = getCharacterAtlasUVScale(data, character);
					uv_matrix = create_uv_matrix(char_atlas_pos.x, char_atlas_pos.y, uv_scale.x, uv_scale.y);
				}
				glUniformMatrix4fv(shader_layouts::standard_uniform::world, 1, 0, (float*)&pos_matrix);
				glUniformMatrix2fv(shader_layouts::standard_uniform::uv, 1, 0, (float*)&uv_matrix);
				glUniform4fv(shader_layouts::standard_uniform::color, 1, (float*)&style.color);
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, char_atlas.gl_handle);
				static_asset_collection.quad_mesh.draw();
			}
			line_char_counter++;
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
		FontData& data = this->data;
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
			if(character != ' ' && character != '\n' && character != '\r')
			{
				const uint32 atlas_index = character / FontData::char_atlas_count;
				const FontData::CharAtlas& atlas = getCharacterAtlas(data, atlas_index);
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

				const vec2 atlas_uv = getCharacterAtlasUV(character);
				const vec2 atlas_uv_end = atlas_uv + getCharacterAtlasUVScale(data, character);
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
