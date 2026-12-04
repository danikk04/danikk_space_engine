#pragma once

#include <span>

#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_framework/sparse_pool_64.h>

namespace danikk_space_engine
{
	/** @brief Owns canonical planet state, settings access, terrain queries, and terrain editing. */
	class PlanetSystem
	{
		danikk_framework::SparsePool64<PlanetData> planets;

	public:
		/**
		 * @brief Creates the planet subsystem.
		 */
		PlanetSystem() = default;
		/**
		 * @brief Logs initialization of the planet subsystem.
		 */
		void init();
		/**
		 * @brief Logs shutdown of canonical planet data.
		 */
		void shutdown();

		/**
		 * @brief Registers a planet on an existing WorldBody and loads its saved terrain edits.
		 */
		PlanetData& createPlanet(PlanetSettingsId settings_id, WorldBodyId world_body_id);
		/**
		 * @brief Removes a registered planet and invalidates its scalar field render cache.
		 */
		void destroyPlanet(PlanetId planet_id);
		/**
		 * @brief Checks whether a planet ID currently belongs to a registered planet.
		 */
		bool isPlanet(PlanetId planet_id) const;
		/**
		 * @brief Finds a registered planet by its stable planet ID.
		 */
		PlanetData* findPlanet(PlanetId planet_id);
		/**
		 * @brief Finds a registered planet by its stable planet ID without allowing mutation.
		 */
		const PlanetData* findPlanet(PlanetId planet_id) const;
		/**
		 * @brief Finds the planet associated with a world-body ID.
		 */
		PlanetData* findPlanetByWorldBodyId(WorldBodyId world_body_id);
		/**
		 * @brief Finds the planet associated with a world-body ID without allowing mutation.
		 */
		const PlanetData* findPlanetByWorldBodyId(WorldBodyId world_body_id) const;
		/**
		 * @brief Checks whether a world-body ID identifies a planet body.
		 */
		bool isPlanetWorldBody(WorldBodyId world_body_id) const;
		/**
		 * @brief Removes the planet attached to a world body.
		 */
		void destroyPlanetForWorldBody(WorldBodyId world_body_id);
		/**
		 * @brief Returns a registered planet or raises a fatal error for an invalid ID.
		 */
		PlanetData& getPlanet(PlanetId planet_id);
		/**
		 * @brief Returns a registered planet as read-only data or raises a fatal error for an invalid ID.
		 */
		const PlanetData& getPlanet(PlanetId planet_id) const;
		/**
		 * @brief Returns all registered planets as read-only data.
		 */
		const danikk_framework::SparsePool64<PlanetData>& getPlanets() const { return planets; }

		/**
		 * @brief Applies and persists a spherical terrain edit on a registered planet.
		 * @param planet_id Planet to modify.
		 * @param position World-space center of the edit sphere.
		 * @param radius Edit sphere radius in metres; nonpositive values are rejected.
		 * @param material_id Fill material, or material ID zero to remove terrain.
		 * @param force Blend factor in [0, 1] for how strongly the edit changes the field.
		 * @return True when the planet was found and the edit was added.
		 */
		bool editPlanetGround(PlanetId planet_id, const glm::dvec3& position,
			double radius, MaterialId material_id, double force = 1.0);
		/**
		 * @brief Removes a terrain edit by its stable planet-local ID.
		 */
		bool removePlanetTerrainEdit(PlanetId planet_id, PlanetTerrainEditId edit_id);
		/**
		 * @brief Returns immutable settings from the planet settings catalog.
		 */
		static const PlanetSettings& getPlanetSettings(PlanetSettingsId id);

		/**
		 * @brief Samples signed terrain density. A positive sample step filters detail for rendering.
		 */
		double getPlanetDensity(PlanetId planet_id, const glm::dvec3& position,
			PlanetTerrainMode mode, double sample_step = 0.0) const;
		/**
		 * @brief Samples the terrain material using the requested cave/edit mode.
		 */
		MaterialId getPlanetMaterial(PlanetId planet_id, const glm::dvec3& position,
			PlanetTerrainMode mode) const;
		/**
		 * @brief Samples a planet-local grid from its first sample using a positive step in metres.
		 * @param sample_counts Number of samples per axis, including both ends.
		 * @param materials Destination in x-fastest order; unselected or void samples keep their value.
		 * @param first_changed Minimum changed sample coordinate, updated by this call.
		 * @param last_changed Maximum changed sample coordinate, updated by this call.
		 * @param sample_mask Optional mask in x-fastest order. Zero entries are left untouched.
		 * @param exterior_mask Optional mask of samples representing the natural exterior at coarse resolution.
		 * @return False when the dimensions, destination, or masks are invalid.
		 */
		bool getPlanetMaterialChunk(PlanetId planet_id, const glm::dvec3& first_position,
			const glm::ivec3& sample_counts, double step, PlanetTerrainMode mode,
			std::span<uint8> materials, glm::ivec3& first_changed, glm::ivec3& last_changed,
			std::span<const uint8> sample_mask = {}, std::span<const uint8> exterior_mask = {}) const;
		/**
		 * @brief Samples density directly from live planet data. Caller protects edits from concurrent mutation.
		 * @param surface_density Optional output for the original heightmap density before caves and edits.
		 */
		static double sampleDensity(const PlanetData& planet, const glm::dvec3& position, PlanetTerrainMode mode,
			double sample_step, double* surface_density = nullptr);
		/** @brief Samples materials directly from live planet data. Caller protects edits from concurrent mutation. */
		static bool sampleMaterialChunk(const PlanetData& planet,
			const glm::dvec3& first_position, const glm::ivec3& sample_counts, double step,
			PlanetTerrainMode mode, std::span<uint8> materials, glm::ivec3& first_changed,
			glm::ivec3& last_changed, std::span<const uint8> sample_mask = {},
			std::span<const uint8> exterior_mask = {}, const glm::dmat3& basis = glm::dmat3(1.0));
		/**
		 * @brief Computes signed height relative to the edited planet surface.
		 */
		double getPlanetHeightAboveSurface(PlanetId planet_id, const glm::dvec3& position) const;
		/**
		 * @brief Blends the nearest planet's atmosphere color into black space by altitude.
		 */
		glm::vec3 getAtmosphereBackgroundColor(const glm::dvec3& world_position) const;
		/**
		 * @brief Samples the edited planet's radial surface distance, optionally omitting fine noise layers.
		 */
		double getPlanetSurfaceRadius(PlanetId planet_id,
			const glm::dvec3& direction,
			PlanetTerrainMode mode, double minimum_wavelength = 0.0) const;
	};

	PlanetSystem& getPlanetSystem();

}
