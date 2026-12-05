#include <cstring>

#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_space_engine/assets/stb.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/gui/system/font.h>

namespace danikk_space_engine
{
	namespace
	{
		bool isWhitespace(char value)
		{
			return value == ' ' || value == '\t' || value == '\r' || value == '\n';
		}

		String trim(const char* first, const char* last)
		{
			while(first < last && isWhitespace(*first))
			{
				++first;
			}
			while(last > first && isWhitespace(*(last - 1)))
			{
				--last;
			}
			return String(first, last);
		}

		bool findMetadataValue(const String& metadata, const String& requested_key, String& value)
		{
			size_t line_start = 0;
			while(line_start < metadata.size())
			{
				size_t line_end = line_start;
				while(line_end < metadata.size() && metadata[line_end] != '\n')
				{
					++line_end;
				}

				const String line = trim(metadata.data() + line_start, metadata.data() + line_end);
				const size_t separator_index = line.findIndex('=');
				if(separator_index < line.size())
				{
					const char* separator = line.data() + separator_index;
					const String key = trim(line.data(), separator);
					if(key.equals(requested_key))
					{
						value = trim(separator + 1, line.data() + line.size());
						return true;
					}
				}

				line_start = line_end + 1;
			}
			return false;
		}

		void skipWhitespace(const char*& position, const char* end)
		{
			while(position < end && isWhitespace(*position))
			{
				++position;
			}
		}

		bool parseUnsigned(const char*& position, const char* end, uint32& value)
		{
			skipWhitespace(position, end);
			if(position == end || *position < '0' || *position > '9')
			{
				return false;
			}
			value = 0;
			while(position < end && *position >= '0' && *position <= '9')
			{
				const uint32 digit = static_cast<uint32>(*position - '0');
				if(value > (UINT32_MAX - digit) / 10)
				{
					return false;
				}
				value = value * 10 + digit;
				++position;
			}
			return true;
		}

		bool parseUnsignedPair(const String& value, uint32& first, uint32& second)
		{
			const char* position = value.data();
			const char* end = position + value.size();
			if(!parseUnsigned(position, end, first) || !parseUnsigned(position, end, second))
			{
				return false;
			}
			skipWhitespace(position, end);
			return position == end;
		}

		void loadMetadata(const String& font_name, String& metadata)
		{
			DataLoader& data_loader = getDataLoader();
			String& asset_path = data_loader.getPath();
			asset_path.clear();
			asset_path << "fonts/" << font_name << "/metadata";
			if(!data_loader.loadData())
			{
				formatFatalError("Cannot load font metadata %", asset_path);
			}
			MemoryBuffer& metadata_buffer = data_loader.getDataBuffer();
			metadata.copyData(reinterpret_cast<const char*>(metadata_buffer.data()), metadata_buffer.size());
		}

		void readPageNames(const String& metadata, DynamicArray<String>& page_names)
		{
			String page_list;
			if(!findMetadataValue(metadata, "default.pages", page_list))
			{
				formatFatalError("Font metadata is missing default.pages");
			}
			const char* position = page_list.data();
			const char* end = position + page_list.size();
			while(position < end)
			{
				const char* page_end = position;
				while(page_end < end && *page_end != ';')
				{
					++page_end;
				}
				String page_name = trim(position, page_end);
				if(page_name.empty())
				{
					formatFatalError("Font metadata contains an empty page name");
				}
				page_names.push(page_name);
				position = page_end < end ? page_end + 1 : end;
			}
			if(page_names.empty())
			{
				formatFatalError("Font metadata declares no pages");
			}
		}

	}

	void FontAtlas::init(uint32 width, uint32 height, const uint8* pixels, size_t pixel_count,
		DynamicArray<FontGlyph>&& glyphs)
	{
		shutdown();
		texture.init(width, height, VK_FORMAT_R8_UNORM, pixels, pixel_count, VK_FILTER_NEAREST);
		this->glyphs = move(glyphs);
	}

	void FontAtlas::shutdown()
	{
		texture.shutdown();
		glyphs.clear();
	}

	const FontGlyph* FontAtlas::findGlyph(uint32 codepoint) const
	{
		uint32 first = 0;
		uint32 last = static_cast<uint32>(glyphs.size());
		while(first < last)
		{
			const uint32 middle = first + (last - first) / 2;
			if(glyphs[middle].codepoint < codepoint)
			{
				first = middle + 1;
			}
			else
			{
				last = middle;
			}
		}
		if(first < glyphs.size() && glyphs[first].codepoint == codepoint)
		{
			return &glyphs[first];
		}
		return nullptr;
	}

	const render::Texture2D& FontAtlas::getTexture() const
	{
		return texture;
	}

	void Font::load(const String& font_name)
	{
		shutdown();
		String metadata;
		loadMetadata(font_name, metadata);
		DynamicArray<String> page_names;
		readPageNames(metadata, page_names);
		for(const String& page_name : page_names)
		{
			String char_size_key;
			char_size_key << page_name << ".char_size";
			String char_size_value;
			uint32 glyph_width = 0;
			uint32 glyph_height = 0;
			if(!findMetadataValue(metadata, char_size_key, char_size_value)
				|| !parseUnsignedPair(char_size_value, glyph_width, glyph_height)
				|| glyph_width == 0 || glyph_height == 0)
			{
				formatFatalError("Invalid font page character size for %", page_name);
			}

			String code_range_key;
			code_range_key << page_name << ".char_code_range";
			String code_range_value;
			uint32 first_codepoint = 0;
			uint32 end_codepoint = 0;
			if(!findMetadataValue(metadata, code_range_key, code_range_value)
				|| !parseUnsignedPair(code_range_value, first_codepoint, end_codepoint)
				|| end_codepoint <= first_codepoint)
			{
				formatFatalError("Invalid font page codepoint range for %", page_name);
			}
			const uint32 glyph_count = end_codepoint - first_codepoint;

			DataLoader& data_loader = getDataLoader();
			String& asset_path = data_loader.getPath();
			asset_path.clear();
			asset_path << "fonts/" << font_name << "/" << page_name << ".png";
			if(!data_loader.loadData())
			{
				formatFatalError("Cannot load font page %", asset_path);
			}
			MemoryBuffer& image_buffer = data_loader.getDataBuffer();
			int image_width = 0;
			int image_height = 0;
			int image_channels = 0;
			uint8* image_pixels = stb::load_from_memory(reinterpret_cast<const uint8*>(image_buffer.data()),
				static_cast<int>(image_buffer.size()), &image_width, &image_height, &image_channels, 1);
			if(image_pixels == nullptr || image_width <= 0 || image_height <= 0
				|| image_width % static_cast<int>(glyph_width) != 0 || image_height % static_cast<int>(glyph_height) != 0
				|| static_cast<uint64>(image_width / glyph_width) * (image_height / glyph_height) < glyph_count)
			{
				stb::image_free(image_pixels);
				formatFatalError("Invalid glyph grid in font page %", page_name);
			}

			const uint32 source_columns = static_cast<uint32>(image_width) / glyph_width;
			DynamicArray<FontGlyph> glyphs;
			glyphs.reserve(glyph_count);
			for(uint32 glyph_index = 0; glyph_index < glyph_count; ++glyph_index)
			{
				const uint32 x = (glyph_index % source_columns) * glyph_width;
				const uint32 y = (glyph_index / source_columns) * glyph_height;
				const float u0 = (x + 0.5f) / image_width;
				const float v0 = (y + 0.5f) / image_height;
				const float u1 = (x + glyph_width - 0.5f) / image_width;
				const float v1 = (y + glyph_height - 0.5f) / image_height;
				glyphs.push(FontGlyph{first_codepoint + glyph_index, vec4(u0, v0, u1, v1),
					vec2(glyph_width, glyph_height), vec2(0.0f), static_cast<float>(glyph_width)});
			}

			FontAtlas& atlas = atlases.pushCtor();
			atlas.init(static_cast<uint32>(image_width), static_cast<uint32>(image_height), image_pixels,
				static_cast<size_t>(image_width) * image_height, move(glyphs));
			stb::image_free(image_pixels);
		}
	}

	void Font::shutdown()
	{
		atlases.clear();
	}

	void Font::addAtlas(FontAtlas&& atlas)
	{
		atlases.pushMove(move(atlas));
	}

	uint32 Font::getAtlasCount() const
	{
		return static_cast<uint32>(atlases.size());
	}

	const FontAtlas& Font::getAtlas(uint32 index) const
	{
		assert(index < atlases.size());
		return atlases[index];
	}

	bool Font::findGlyph(uint32 codepoint, uint32& atlas_index, const FontGlyph*& glyph) const
	{
		for(uint32 index = 0; index < atlases.size(); ++index)
		{
			glyph = atlases[index].findGlyph(codepoint);
			if(glyph != nullptr)
			{
				atlas_index = index;
				return true;
			}
		}
		atlas_index = UINT32_MAX;
		glyph = nullptr;
		return false;
	}
}
