#pragma once

#include <danikk_framework/array.h>

#include <danikk_space_engine/systems/material/data.h>

namespace danikk_space_engine
{
	class MaterialSystem;
	MaterialSystem& getMaterialSystem();

	/** @brief Owns built-in material metadata and GPU textures for the application lifetime. */
	class MaterialSystem
	{
		danikk_framework::Array<MaterialData, default_materials::count> materials; 	/** Stable ID-indexed material catalog. */
		bool loaded = false; 					/** True after all material images have been uploaded. */

		friend MaterialSystem& getMaterialSystem();
		MaterialSystem() = default;
		MaterialSystem(const MaterialSystem&) = delete;
		MaterialSystem& operator=(const MaterialSystem&) = delete;

		void loadTexture(MaterialData& material, const char* path);

	public:
		void load();
		void shutdown();
		bool isLoaded() const;
		size_t getMaterialCount() const;
		MaterialId getMaterialID(const char* system_name) const;
		MaterialData& getMaterial(MaterialId id);
		const MaterialData& getMaterial(MaterialId id) const;
	};
}
