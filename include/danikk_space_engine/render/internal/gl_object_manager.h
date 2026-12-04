#pragma once

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	/** @brief Reuses GL object names by type; release returns a name to its pool without deleting it. */
	class GLObjectManager
	{
	public:
		uint32 acquireBuffer();
		void releaseBuffer(uint32 buffer);
		uint32 acquireTexture();
		void releaseTexture(uint32 texture);
		uint32 acquireVertexArray();
		void releaseVertexArray(uint32 vertex_array);

	private:
		friend GLObjectManager& getGlObjectManager();

		GLObjectManager() = default;
		GLObjectManager(const GLObjectManager&) = delete;
		GLObjectManager& operator=(const GLObjectManager&) = delete;

		DynamicArray<uint32> free_buffers;
		DynamicArray<uint32> free_textures;
		DynamicArray<uint32> free_vertex_arrays;
	};

	GLObjectManager& getGlObjectManager();
}
