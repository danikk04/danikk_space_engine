#include <danikk_framework/log.h>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	namespace
	{
		const PlanetSettings planet_settings[planet_settings_ids::count] =
		{
			{
				.system_name = "earth",
				.radius = 6371000.0,
				.core_radius = 3480000.0,
				.surface_gravity = 9.8,
				.atmosphere_color = glm::vec3(0.2f, 0.4f, 0.8f),
				.atmosphere_height = 100000.0,
				.noise_seed = 0,
				.terrain_noise_reference_radius = 6371000.0,
				.maximum_terrain_relief = 24000.0,
				.earth_noise_salts = {
					.continents = 0x243F6A8885A308D3ull,
					.continental_regions = 0x13198A2E03707344ull,
					.coastline = 0x9E3779B97F4A7C15ull,
					.mountain_mask = 0x94D049BB133111EBull,
					.mountain_ridges = 0xA4093822299F31D0ull,
					.mountain_foothills = 0x082EFA98EC4E6C89ull,
					.surface_detail_coarse = 0x452821E638D01377ull,
					.surface_detail_medium = 0xBE5466CF34E90C6Cull,
					.surface_detail_fine = 0x3F84D5B5B5470917ull,
					.high_altitude_rock = 0x9216D5D98979FB1Bull
				}
			},
			{
				.system_name = "test",
				.radius = 1000.0,
				.core_radius = 546.2,
				.surface_gravity = 9.8,
				.atmosphere_color = glm::vec3(0.2f, 0.4f, 0.8f),
				.atmosphere_height = 1000.0,
				.noise_seed = 1,
				.terrain_noise_reference_radius = 6371000.0,
				.maximum_terrain_relief = 24000.0,
				.earth_noise_salts = {
					.continents = 0x243F6A8885A308D3ull,
					.continental_regions = 0x13198A2E03707344ull,
					.coastline = 0x9E3779B97F4A7C15ull,
					.mountain_mask = 0x94D049BB133111EBull,
					.mountain_ridges = 0xA4093822299F31D0ull,
					.mountain_foothills = 0x082EFA98EC4E6C89ull,
					.surface_detail_coarse = 0x452821E638D01377ull,
					.surface_detail_medium = 0xBE5466CF34E90C6Cull,
					.surface_detail_fine = 0x3F84D5B5B5470917ull,
					.high_altitude_rock = 0x9216D5D98979FB1Bull
				}
			}
		};
	}

	const PlanetSettings& PlanetSystem::getPlanetSettings(PlanetSettingsId id)
	{
		if(id >= planet_settings_ids::count)
			danikk_space_engine::formatFatalError("Invalid planet settings ID %", id);
		return planet_settings[id];
	}

}
