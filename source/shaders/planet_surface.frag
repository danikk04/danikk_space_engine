#version 450

layout(set = 0, binding = 0) uniform sampler3D density_atlas;
layout(set = 0, binding = 1) uniform usampler3D material_atlas;
layout(set = 0, binding = 2) uniform sampler3D gradient_atlas;
layout(std140, set = 0, binding = 3) uniform PlanetRenderData
{
	vec4 camera_right_tan_fov;
	vec4 camera_up_aspect;
	vec4 camera_front_max_distance;
	vec4 camera_position_radius;
	vec4 camera_altitude;
	vec4 lod_origin_step[8];
	ivec4 lod_state;
} render_data;

layout(location = 0) out vec4 output_color;

ivec3 wrapNoiseCell(ivec3 cell, ivec3 period)
{
	return ((cell % period) + period) % period;
}

float stoneLatticeHash(ivec3 cell)
{
	uvec3 value = uvec3(cell);
	uint hash = value.x * 1597334677u ^ value.y * 3812015801u ^ value.z * 2798796415u;
	hash ^= hash >> 16;
	hash *= 2246822519u;
	hash ^= hash >> 13;
	hash *= 3266489917u;
	hash ^= hash >> 16;
	return float(hash & 0x00ffffffu) / 16777215.0;
}

float periodicStoneNoise(vec3 point, float frequency)
{
	vec3 grid = point * frequency;
	ivec3 cell = ivec3(floor(grid));
	ivec3 period = ivec3(round(vec3(32.0 * frequency)));
	vec3 fraction = fract(grid);
	vec3 blend = fraction * fraction * (3.0 - 2.0 * fraction);
	float corners[8];
	for(int corner = 0; corner < 8; ++corner)
	{
		ivec3 offset = ivec3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
		corners[corner] = stoneLatticeHash(wrapNoiseCell(cell + offset, period));
	}
	float x00 = mix(corners[0], corners[1], blend.x);
	float x10 = mix(corners[2], corners[3], blend.x);
	float x01 = mix(corners[4], corners[5], blend.x);
	float x11 = mix(corners[6], corners[7], blend.x);
	return mix(mix(x00, x10, blend.y), mix(x01, x11, blend.y), blend.z);
}

vec3 proceduralStoneTexture(vec3 point, float lod_step)
{
	float broad = periodicStoneNoise(point, 0.125);
	float aggregate = broad * 0.42;
	float total_weight = 0.42;
	float grain = 0.5;
	if(lod_step < 8.0)
	{
		float medium = periodicStoneNoise(point, 0.5);
		aggregate += medium * 0.25;
		total_weight += 0.25;
	}
	if(lod_step < 4.0)
	{
		float fine = periodicStoneNoise(point, 2.0);
		aggregate += fine * 0.20;
		total_weight += 0.20;
	}
	if(lod_step < 2.0)
	{
		grain = periodicStoneNoise(point, 8.0);
		aggregate += grain * 0.13;
		total_weight += 0.13;
	}
	aggregate /= total_weight;
	float strata = smoothstep(0.42, 0.68, aggregate + (broad - 0.5) * 0.2);
	vec3 dark_stone = vec3(0.19, 0.20, 0.21);
	vec3 light_stone = vec3(0.49, 0.47, 0.43);
	vec3 color = mix(dark_stone, light_stone, strata);
	float mineral_grain = smoothstep(0.76, 0.94, grain) * 0.16;
	return color + vec3(mineral_grain);
}

vec3 proceduralStoneColor(vec3 point, float lod_step)
{
	return proceduralStoneTexture(point, lod_step);
}

bool sampleField(int lod, vec3 ray_offset, out float density, out uint material, out vec3 normal)
{
	vec4 lod_data = render_data.lod_origin_step[lod];
	vec3 grid = (ray_offset - lod_data.xyz) / lod_data.w;
	if(any(lessThan(grid, vec3(0.0))) || any(greaterThanEqual(grid, vec3(47.0)))) return false;
	ivec3 cell = ivec3(floor(grid));
	ivec3 atlas_offset = ivec3((lod & 1) * 48, ((lod >> 1) & 1) * 48, ((lod >> 2) & 1) * 48);
	ivec3 density_position = cell + atlas_offset;
	vec3 atlas_coordinate = (grid + vec3(atlas_offset) + 0.5) / vec3(textureSize(density_atlas, 0));
	density = textureLod(density_atlas, atlas_coordinate, 0.0).r * lod_data.w;
	material = 0u;
	float nearest_material_distance = 4.0;
	for(int corner = 0; corner < 8; ++corner)
	{
		ivec3 offset = ivec3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
		uint candidate_material = texelFetch(material_atlas, density_position + offset, 0).r;
		if(candidate_material == 0u)
		{
			continue;
		}
		vec3 delta = grid - vec3(cell + offset);
		float material_distance = dot(delta, delta);
		if(material_distance < nearest_material_distance)
		{
			material = candidate_material;
			nearest_material_distance = material_distance;
		}
	}
	normal = normalize(textureLod(gradient_atlas, atlas_coordinate, 0.0).xyz);
	return true;
}

vec3 terrainSurfaceColor(int lod, vec3 point)
{
	vec4 lod_data = render_data.lod_origin_step[lod];
	return proceduralStoneTexture(point, lod_data.w);
}

float densityCrossingFraction(float previous_density, float density)
{
	float density_delta = previous_density - density;
	return abs(density_delta) > 1e-6
		? clamp(previous_density / density_delta, 0.0, 1.0) : 0.5;
}

void main()
{
	if(render_data.lod_state.y <= 0)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	vec2 ndc = gl_FragCoord.xy / vec2(render_data.lod_state.zw) * 2.0 - 1.0;
	vec3 direction = normalize(render_data.camera_front_max_distance.xyz
		+ render_data.camera_right_tan_fov.xyz * ndc.x * render_data.camera_right_tan_fov.w * render_data.camera_up_aspect.w
		- render_data.camera_up_aspect.xyz * ndc.y * render_data.camera_right_tan_fov.w);
	float sphere_b = dot(render_data.camera_position_radius.xyz, direction);
	float sphere_c = dot(render_data.camera_position_radius.xyz, render_data.camera_position_radius.xyz)
		- render_data.camera_position_radius.w * render_data.camera_position_radius.w;
	float sphere_discriminant = sphere_b * sphere_b - sphere_c;
	if(sphere_discriminant < 0.0)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	float sphere_root = sqrt(sphere_discriminant);
	float sphere_near = -sphere_b - sphere_root;
	float sphere_far = -sphere_b + sphere_root;
	if(sphere_far <= 0.0)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	float distance = max(sphere_near, 0.0);
	float maximum_distance = min(sphere_far, render_data.camera_front_max_distance.w);
	float previous_density = -1.0;
	float previous_distance = distance;
	vec3 previous_normal = vec3(0.0, 1.0, 0.0);
	bool has_previous_sample = false;
	bool underwater_pass = false;
	float water_entry_distance = 0.0;
	vec3 water_entry_color = vec3(0.08, 0.25, 0.63);
	for(int iteration = 0; iteration < 4096 && distance < maximum_distance; ++iteration)
	{
		int selected_lod = -1;
		float step = 1.0;
		float density = -1.0;
		uint material = 0u;
		vec3 normal = vec3(0.0, 1.0, 0.0);
		for(int lod = 0; lod < 8; ++lod)
		{
			if((render_data.lod_state.x & (1 << lod)) == 0) continue;
			step = render_data.lod_origin_step[lod].w;
			if(distance > 24.0 * step) continue;
			if(sampleField(lod, direction * distance, density, material, normal))
			{
				selected_lod = lod;
				break;
			}
		}
		if(selected_lod < 0)
		{
			distance += step * 0.5;
			previous_density = -1.0;
			has_previous_sample = false;
			continue;
		}
		if(selected_lod + 1 < 8 && distance > step * 12.0
			&& (render_data.lod_state.x & (1 << (selected_lod + 1))) != 0)
		{
			float parent_density;
			uint parent_material;
			vec3 parent_normal;
			if(sampleField(selected_lod + 1, direction * distance, parent_density, parent_material, parent_normal))
			{
				float transition = smoothstep(step * 12.0, step * 24.0, distance);
				density = mix(density, parent_density, transition);
				normal = normalize(mix(normal, parent_normal, transition));
				if(transition >= 0.5) material = parent_material;
			}
		}
		if(!has_previous_sample)
		{
			previous_density = density;
			previous_distance = distance;
			previous_normal = normal;
			underwater_pass = material == 4u;
			if(underwater_pass)
			{
				water_entry_color = proceduralStoneColor(
					render_data.camera_altitude.yzw + direction * distance,
					render_data.lod_origin_step[selected_lod].w);
			}
			has_previous_sample = true;
			distance += max(step * 0.5, 0.25);
			continue;
		}
		float crossing_fraction = densityCrossingFraction(previous_density, density);
		float crossing_distance = mix(previous_distance, distance, crossing_fraction);
		vec3 crossing_normal = normalize(mix(previous_normal, normal, crossing_fraction));
		if(underwater_pass)
		{
			float water_exit_distance = previous_density > 0.0 && density <= 0.0
				? crossing_distance : distance;
			float water_distance = water_exit_distance - water_entry_distance;
			if(water_distance >= 5.0 || (previous_density > 0.0 && density <= 0.0))
			{
				output_color = vec4(water_entry_color, 1.0);
				return;
			}
			if(material != 4u && density > 0.0)
			{
				float hit_distance = previous_density <= 0.0 ? crossing_distance : distance;
				vec3 hit_normal = previous_density <= 0.0 ? crossing_normal : normal;
				float light = 0.32 + 0.68 * max(dot(normalize(-hit_normal), normalize(vec3(0.3, 0.8, 0.4))), 0.0);
				vec3 hit_position = render_data.camera_altitude.yzw + direction * hit_distance;
				vec3 terrain_color = terrainSurfaceColor(selected_lod, hit_position) * light;
				float transparency = 1.0 - smoothstep(100.0, 200.0, render_data.camera_altitude.x);
				float water_blend = mix(1.0, 0.5 + 0.1 * water_distance, transparency);
				output_color = vec4(mix(terrain_color, water_entry_color, water_blend), 1.0);
				return;
			}
		}
		else if(previous_density <= 0.0 && density > 0.0)
		{
			if(material == 4u)
			{
				underwater_pass = true;
				water_entry_distance = crossing_distance;
				water_entry_color = proceduralStoneColor(
					render_data.camera_altitude.yzw + direction * crossing_distance,
					render_data.lod_origin_step[selected_lod].w);
			}
			else
			{
				float light = 0.32 + 0.68 * max(dot(normalize(-crossing_normal), normalize(vec3(0.3, 0.8, 0.4))), 0.0);
				vec3 hit_position = render_data.camera_altitude.yzw + direction * crossing_distance;
				output_color = vec4(terrainSurfaceColor(selected_lod, hit_position) * light, 1.0);
				return;
			}
		}
		previous_density = density;
		previous_distance = distance;
		previous_normal = normal;
		distance += max(step * 0.5, 0.25);
	}
	output_color = vec4(0.01, 0.02, 0.04, 1.0);
}
