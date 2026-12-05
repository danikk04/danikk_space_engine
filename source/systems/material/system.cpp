#include <climits>
#include <cstring>

#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_space_engine/assets/stb.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/systems/material/system.h>

namespace danikk_space_engine
{
	MaterialData::MaterialData(const char* material_system_name, uint32 hexrgb_color)
		: system_name(material_system_name),
		  color(
			((hexrgb_color >> 16) & 0xFF) / 255.0f,
			((hexrgb_color >> 8) & 0xFF) / 255.0f,
			(hexrgb_color & 0xFF) / 255.0f
		  )
	{
	}

	MaterialSystem& getMaterialSystem()
	{
		static MaterialSystem system;
		return system;
	}

	void MaterialSystem::load()
	{
		if(loaded)
		{
			return;
		}
		if(materials.size() == 0)
		{
			materials.addsize(default_materials::count);
		}
		materials[default_materials::void_material] = MaterialData("void", 0x000000);
		materials[default_materials::grass] = MaterialData("grass", 0x91BD59);
		materials[default_materials::stone] = MaterialData("stone", 0xFFFFFF);
		materials[default_materials::lava] = MaterialData("lava", 0xFFFFFF);
		materials[default_materials::water] = MaterialData("water", 0x3F76E4);
		materials[default_materials::magma] = MaterialData("magma", 0xFFFFFF);
		materials[default_materials::build_part] = MaterialData("build_part", 0xA6ADB8);
		materials[default_materials::dirt] = MaterialData("dirt", 0xFFFFFF);
		materials[default_materials::sand] = MaterialData("sand", 0xFFFFFF);

		loadTexture(materials[default_materials::void_material], nullptr);
		loadTexture(materials[default_materials::grass], "textures/grass_32x32.png");
		loadTexture(materials[default_materials::stone], "textures/stone_32x32.png");
		loadTexture(materials[default_materials::lava], "textures/lava_32x32.png");
		loadTexture(materials[default_materials::water], "textures/water_32x32.png");
		loadTexture(materials[default_materials::magma], "textures/magma_32x32.png");
		loadTexture(materials[default_materials::build_part], nullptr);
		loadTexture(materials[default_materials::dirt], "textures/dirt_32x32.png");
		loadTexture(materials[default_materials::sand], "textures/sand_32x32.png");
		loaded = true;
	}

	void MaterialSystem::loadTexture(MaterialData& material, const char* path)
	{
		if(path == nullptr)
		{
			const uint8 white_pixel[] = {255, 255, 255, 255};
			material.texture.init(1, 1, VK_FORMAT_R8G8B8A8_UNORM, white_pixel, sizeof(white_pixel),
				VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_REPEAT);
			return;
		}

		DataLoader& data_loader = getDataLoader();
		String& asset_path = data_loader.getPath();
		asset_path = path;
		if(!data_loader.loadData())
		{
			formatFatalError("Cannot load material texture % for material %", path, material.system_name);
		}
		MemoryBuffer& image_buffer = data_loader.getDataBuffer();
		if(image_buffer.size() > static_cast<size_t>(INT_MAX))
		{
			formatFatalError("Material texture % is too large to decode", path);
		}
		int image_width = 0;
		int image_height = 0;
		uint8* image_pixels = stb::load_from_memory(reinterpret_cast<const uint8*>(image_buffer.data()),
			static_cast<int>(image_buffer.size()), &image_width, &image_height, nullptr, 4);
		if(image_pixels == nullptr || image_width <= 0 || image_height <= 0)
		{
			stb::image_free(image_pixels);
			formatFatalError("Cannot decode material texture %", path);
		}
		const size_t pixel_count = static_cast<size_t>(image_width) * image_height;
		material.texture.init(static_cast<uint32>(image_width), static_cast<uint32>(image_height),
			VK_FORMAT_R8G8B8A8_UNORM, image_pixels, pixel_count * 4, VK_FILTER_LINEAR,
			VK_SAMPLER_ADDRESS_MODE_REPEAT);
		stb::image_free(image_pixels);
	}

	void MaterialSystem::shutdown()
	{
		for(MaterialData& material : materials)
		{
			material.texture.shutdown();
			material.system_name = nullptr;
		}
		loaded = false;
	}

	bool MaterialSystem::isLoaded() const
	{
		return loaded;
	}

	size_t MaterialSystem::getMaterialCount() const
	{
		return loaded ? materials.size() : 0;
	}

	MaterialId MaterialSystem::getMaterialID(const char* system_name) const
	{
		if(system_name == nullptr)
		{
			return default_materials::void_material;
		}
		for(MaterialId id = 0; id < materials.size(); ++id)
		{
			const char* candidate = materials[id].system_name;
			if(candidate != nullptr && std::strcmp(candidate, system_name) == 0)
			{
				return id;
			}
		}
		return default_materials::void_material;
	}

	MaterialData& MaterialSystem::getMaterial(MaterialId id)
	{
		if(!loaded || id >= materials.size())
		{
			formatFatalError("Invalid material ID %", id);
		}
		return materials[id];
	}

	const MaterialData& MaterialSystem::getMaterial(MaterialId id) const
	{
		if(!loaded || id >= materials.size())
		{
			formatFatalError("Invalid material ID %", id);
		}
		return materials[id];
	}
}
