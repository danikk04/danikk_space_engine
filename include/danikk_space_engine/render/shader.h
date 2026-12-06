#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_framework/memory_buffer.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	/** @brief Owns a shader module, loading packaged SPIR-V or compiling linked development sources. */
	class Shader
	{
	public:
		Shader();
		~Shader();
		Shader(const Shader&) = delete;
		Shader& operator=(const Shader&) = delete;

		void init(const String& path);
		void shutdown();
		VkShaderModule getModule() const;

	private:
		void createModule(const String& path, MemoryBuffer& shader_data);
		bool preprocessAndCompileSource(const String& path, MemoryBuffer& shader_data);
		String readSourceFile(const String& path) const;
		String quoteShellPath(const String& path) const;
		static String trimPreprocessorLine(const String& line);
		static bool containsPath(const DynamicArray<String>& paths, const String& path);
		static bool hasPragmaOnce(const String& source);
		void preprocessShaderFile(const String& source_path, String& output,
			DynamicArray<String>& once_paths, DynamicArray<String>& include_stack) const;

		VkDevice device;					/** Device used to create and destroy this shader module. */
		VkShaderModule module;				/** One compiled shader module, independent of pipeline stage. */
	};
}
