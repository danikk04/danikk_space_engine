#pragma once

#include <danikk_framework/array.h>

#include <danikk_space_engine/systems/material/data.h>

namespace danikk_space_engine
{
	class MaterialSystem;
	MaterialSystem& getMaterialSystem();

	/** @brief Owns the built-in material identity catalog for the application lifetime. */
	class MaterialSystem
	{
		danikk_framework::Array<MaterialData, default_materials::count> materials; 	/** Stable ID-indexed material catalog. */
		bool loaded = false; 					/** True after the built-in material catalog is populated. */

		friend MaterialSystem& getMaterialSystem();
		MaterialSystem() = default;
		MaterialSystem(const MaterialSystem&) = delete;
		MaterialSystem& operator=(const MaterialSystem&) = delete;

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
