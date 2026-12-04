#include <danikk_space_engine/material.h>

#include <danikk_framework/cstring_functions.h>

namespace danikk_space_engine
{
	namespace
	{
		DynamicArray<MaterialDefinition> material_list;
	}

	/**
	 * @brief Creates a material definition and decodes its packed RGB tint.
	 * @param name Stable material name used by getMaterialID().
	 * @param hexrgb_color Packed 0xRRGGBB color converted to normalized channel values.
	 */
	MaterialDefinition::MaterialDefinition(const char* name, uint32 hexrgb_color)
		: name(name),
		  color(
			((hexrgb_color >> 16) & 0xFF) / 255.0f,
			((hexrgb_color >> 8) & 0xFF) / 255.0f,
			(hexrgb_color & 0xFF) / 255.0f
		  )
	{}

	/**
	 * @brief Populates the process-wide material catalog once in the ID order declared by default_materials.
	 *
	 * The insertion sequence is part of the serialized/runtime ID contract: void, grass, stone,
	 * lava, water, magma, build_part, dirt, and sand must stay aligned with the constants in `default_materials`.
	 * Repeated calls do nothing after the first population. Grass and water carry explicit tint
	 * colors. Build parts use a plain gray tint.
	 */
	void loadMaterials()
	{

		if(material_list.size() != 0)
		{
			return;
		}

		material_list.pushCtor("void", 0x000000);
		material_list.pushCtor("grass", 0x91BD59);
		material_list.pushCtor("stone", 0xFFFFFF);
		material_list.pushCtor("lava", 0xFFFFFF);
		material_list.pushCtor("water", 0x3F76E4);
		material_list.pushCtor("magma", 0xFFFFFF);
		material_list.pushCtor("build_part", 0xA6ADB8);
		material_list.pushCtor("dirt", 0xFFFFFF);
		material_list.pushCtor("sand", 0xFFFFFF);
	}

	/**
	 * @brief Performs a linear exact-name lookup in the material catalog.
	 * @param name Null-terminated material name.
	 * @return Catalog index for a match, or the void material ID when no name matches.
	 */
	MaterialId getMaterialID(const char* name)
	{
		for(index_t i = 0; i < material_list.size(); i++)
		{
			if(strequal(material_list[i].name, name))
			{
				return static_cast<MaterialId>(i);
			}
		}
		return default_materials::void_material;
	}

	/**
	 * @brief Returns the number of definitions currently stored in the material catalog.
	 * @return Material catalog length.
	 */
	size_t getMaterialCount()
	{
		return material_list.size();
	}

	/**
	 * @brief Returns a mutable material definition using its ID as a direct array index.
	 * @param id Valid index into material_list.
	 * @return Reference to the requested definition. No bounds check is performed here.
	 */
	MaterialDefinition& getMaterial(MaterialId id)
	{
		return material_list[id];
	}
}
