#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/vulkan_context.h>
#include <danikk_space_engine/render/shader.h>

namespace danikk_space_engine::render
{
	Shader::Shader() : device(VK_NULL_HANDLE), module(VK_NULL_HANDLE)
	{
	}

	Shader::~Shader()
	{
		shutdown();
	}

	void Shader::init(const String& path)
	{
		shutdown();
		device = getVulkanContext().getDevice();
		DataLoader& data_loader = getDataLoader();
		data_loader.getPath() = path;
		if(!data_loader.loadData())
		{
			formatFatalError("Cannot load SPIR-V shader data %", path);
		}
		MemoryBuffer& shader_data = data_loader.getDataBuffer();
		if(shader_data.size() < sizeof(uint32) * 5 || shader_data.size() % sizeof(uint32) != 0)
		{
			formatFatalError("Invalid SPIR-V shader data size for %", path);
		}
		const uint32* code = reinterpret_cast<const uint32*>(shader_data.data());
		if(code[0] != 0x07230203)
		{
			formatFatalError("Invalid SPIR-V magic number in %", path);
		}

		VkShaderModuleCreateInfo create_info{};
		create_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
		create_info.codeSize = shader_data.size();
		create_info.pCode = code;
		const VkResult result = vkCreateShaderModule(device, &create_info, nullptr, &module);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create shader module for %: VkResult %", path, static_cast<int32>(result));
		}
	}

	void Shader::shutdown()
	{
		if(module != VK_NULL_HANDLE && device != VK_NULL_HANDLE)
		{
			vkDestroyShaderModule(device, module, nullptr);
		}
		module = VK_NULL_HANDLE;
		device = VK_NULL_HANDLE;
	}

	VkShaderModule Shader::getModule() const
	{
		return module;
	}
}
