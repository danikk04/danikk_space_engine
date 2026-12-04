#include <glad/glad.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/render/texture.h>

#include <danikk_space_engine/assets/stb.h>
#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_space_engine/render/internal/gl_object_manager.h>
#include <danikk_framework/log.h>

namespace danikk_space_engine
{
	uint& Texture::handle()
	{
		return texture_handle;
	}

    Texture::Texture(const char* name)
    {
        load(name);
    }

	void Texture::free()
	{
		if(texture_handle != 0)
		{
			const uint released_handle = texture_handle;
			getGlObjectManager().releaseTexture(released_handle);
			texture_handle = 0;
		}
	}

	Texture::~Texture() { free(); }

	bool Texture::isNull()
	{
		return texture_handle == 0;
	}

    void Texture::load(const char* name)
    {
        free();

		uint texture_handle = 0;
		int width = 0;
		int height = 0;
		int channels = 0;
		int format = 0;
		DataLoader& data_loader = getDataLoader();
		String& asset_path = data_loader.getPath();
		asset_path.clear();
		asset_path << "textures/" << name << ".png";
		if(data_loader.loadData())
		{
			MemoryBuffer& data_buffer = data_loader.getDataBuffer();
			char* data = (char*)stb::load_from_memory((uint8*)data_buffer.data(),
				data_buffer.size(), &width, &height, &channels, 0);
			if(channels >= 3 && channels <= 4)
			{
				if(channels == 3)
				{
					format = GL_RGB;
				}
				else if(channels == 4)
				{
					format = GL_RGBA;
				}
				texture_handle = getGlObjectManager().acquireTexture();
				glBindTexture(GL_TEXTURE_2D, texture_handle);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, format, GL_UNSIGNED_BYTE, data);
				glBindTexture(GL_TEXTURE_2D, 0);
			}
			else
			{
				texture_handle = 0;
				danikk_framework::formatLogWarning("Mismatch color channels for texture \"%\"", name);
			}
			stb::image_free(data);
		}
		else
		{
			texture_handle = 0;
			danikk_framework::formatLogWarning("Failed to load texture %", name);
		}
		this->texture_handle = texture_handle;
	}

	void Texture::bind(uint32 index)
	{
		glActiveTexture(GL_TEXTURE0 + index);
		glBindTexture(GL_TEXTURE_2D, texture_handle);
	}
}
