#pragma once

#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine::render
{
	/** @brief Owns one Vulkan shader module loaded from a SPIR-V data file. */
	class Shader
	{
	public:
		Shader();
		~Shader();
		Shader(const Shader&) = delete;
		Shader& operator=(const Shader&) = delete;

		void init(VkDevice device, const String& path);
		void shutdown();
		VkShaderModule getModule() const;

	private:
		VkDevice device;					/** Device used to create and destroy this shader module. */
		VkShaderModule module;				/** One compiled shader module, independent of pipeline stage. */
	};
}
