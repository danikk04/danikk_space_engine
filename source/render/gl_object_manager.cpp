#include <glad/glad.h>

#include <danikk_space_engine/render/internal/gl_object_manager.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr size_t generated_object_batch_size = 64;
	}

	GLObjectManager& getGlObjectManager()
	{
		static GLObjectManager manager;
		return manager;
	}

	uint32 GLObjectManager::acquireBuffer()
	{
		if(free_buffers.empty())
		{
			free_buffers.resize(generated_object_batch_size);
			glGenBuffers(static_cast<GLsizei>(free_buffers.size()), free_buffers.data());
		}
		return free_buffers.pop();
	}

	void GLObjectManager::releaseBuffer(uint32 buffer)
	{
		if(free_buffers.data() != nullptr)
		{
			free_buffers.push(buffer);
		}
	}

	uint32 GLObjectManager::acquireTexture()
	{
		if(free_textures.empty())
		{
			free_textures.resize(generated_object_batch_size);
			glGenTextures(static_cast<GLsizei>(free_textures.size()), free_textures.data());
		}
		return free_textures.pop();
	}

	void GLObjectManager::releaseTexture(uint32 texture)
	{
		if(free_textures.data() != nullptr)
		{
			free_textures.push(texture);
		}
	}

	uint32 GLObjectManager::acquireVertexArray()
	{
		if(free_vertex_arrays.empty())
		{
			free_vertex_arrays.resize(generated_object_batch_size);
			glGenVertexArrays(static_cast<GLsizei>(free_vertex_arrays.size()), free_vertex_arrays.data());
		}
		return free_vertex_arrays.pop();
	}

	void GLObjectManager::releaseVertexArray(uint32 vertex_array)
	{
		if(free_vertex_arrays.data() != nullptr)
		{
			free_vertex_arrays.push(vertex_array);
		}
	}
}
