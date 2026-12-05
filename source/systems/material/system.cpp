#include <cstring>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/systems/material/system.h>

namespace danikk_space_engine
{
	MaterialData::MaterialData(const char* material_system_name)
		: system_name(material_system_name)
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
		materials[default_materials::void_material] = MaterialData("void");
		materials[default_materials::grass] = MaterialData("grass");
		materials[default_materials::stone] = MaterialData("stone");
		materials[default_materials::lava] = MaterialData("lava");
		materials[default_materials::water] = MaterialData("water");
		materials[default_materials::magma] = MaterialData("magma");
		materials[default_materials::build_part] = MaterialData("build_part");
		materials[default_materials::dirt] = MaterialData("dirt");
		materials[default_materials::sand] = MaterialData("sand");

		loaded = true;
	}

	void MaterialSystem::shutdown()
	{
		for(MaterialData& material : materials)
		{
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
