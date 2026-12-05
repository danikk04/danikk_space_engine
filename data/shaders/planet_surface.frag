#version 450

layout(set = 0, binding = 0) uniform sampler3D density_atlas;
layout(set = 0, binding = 1) uniform usampler3D material_atlas;
layout(set = 0, binding = 2) uniform sampler3D gradient_atlas;
layout(set = 0, binding = 3) uniform sampler2D material_texture_void;
layout(set = 0, binding = 4) uniform sampler2D material_texture_grass;
layout(set = 0, binding = 5) uniform sampler2D material_texture_stone;
layout(set = 0, binding = 6) uniform sampler2D material_texture_lava;
layout(set = 0, binding = 7) uniform sampler2D material_texture_water;
layout(set = 0, binding = 8) uniform sampler2D material_texture_magma;
layout(set = 0, binding = 9) uniform sampler2D material_texture_build_part;
layout(set = 0, binding = 10) uniform sampler2D material_texture_dirt;
layout(set = 0, binding = 11) uniform sampler2D material_texture_sand;
layout(std140, set = 0, binding = 12) uniform PlanetRenderData
{
	vec4 camera_right_tan_fov;
	vec4 camera_up_aspect;
	vec4 camera_front_max_distance;
	vec4 camera_position_radius;
	vec4 camera_altitude;
	vec4 lod_origin_step[8];
	ivec4 lod_state;
	vec4 material_tints[9];
} render_data;

layout(location = 0) out vec4 output_color;

vec3 sampleMaterialTexture(uint material, vec2 uv)
{
	if(material == 1u) return texture(material_texture_grass, uv).rgb;
	if(material == 2u) return texture(material_texture_stone, uv).rgb;
	if(material == 3u) return texture(material_texture_lava, uv).rgb;
	if(material == 4u) return texture(material_texture_water, uv).rgb;
	if(material == 5u) return texture(material_texture_magma, uv).rgb;
	if(material == 6u) return texture(material_texture_build_part, uv).rgb;
	if(material == 7u) return texture(material_texture_dirt, uv).rgb;
	if(material == 8u) return texture(material_texture_sand, uv).rgb;
	return texture(material_texture_void, uv).rgb;
}

vec3 materialColor(uint material, vec3 point, vec3 normal)
{
	if(material == 0u)
	{
		material = 2u;
	}
	vec3 projection_weights = abs(normal);
	projection_weights /= max(projection_weights.x + projection_weights.y + projection_weights.z, 1e-5);
	vec3 x_projection = sampleMaterialTexture(material, point.zy);
	vec3 y_projection = sampleMaterialTexture(material, point.xz);
	vec3 z_projection = sampleMaterialTexture(material, point.xy);
	vec3 texture_color = x_projection * projection_weights.x
		+ y_projection * projection_weights.y + z_projection * projection_weights.z;
	return texture_color * render_data.material_tints[min(material, 8u)].rgb;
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

vec3 terrainMaterialColor(int lod, vec3 ray_offset, vec3 point, vec3 normal)
{
	vec4 lod_data = render_data.lod_origin_step[lod];
	vec3 grid = clamp((ray_offset - lod_data.xyz) / lod_data.w, vec3(0.0), vec3(46.999));
	ivec3 cell = ivec3(floor(grid));
	ivec3 atlas_offset = ivec3((lod & 1) * 48, ((lod >> 1) & 1) * 48, ((lod >> 2) & 1) * 48);
	vec3 fraction = grid - vec3(cell);
	float material_weights[9];
	for(int material_index = 0; material_index < 9; ++material_index)
	{
		material_weights[material_index] = 0.0;
	}
	for(int corner = 0; corner < 8; ++corner)
	{
		ivec3 offset = ivec3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
		uint candidate_material = texelFetch(material_atlas, cell + atlas_offset + offset, 0).r;
		if(candidate_material == 0u || candidate_material == 4u || candidate_material >= 9u)
		{
			continue;
		}
		vec3 axis_weight = mix(vec3(1.0) - fraction, fraction, vec3(offset));
		material_weights[candidate_material] += axis_weight.x * axis_weight.y * axis_weight.z;
	}
	uint first_material = 2u;
	uint second_material = 0u;
	float first_weight = 0.0;
	float second_weight = 0.0;
	for(uint material_index = 1u; material_index < 9u; ++material_index)
	{
		float weight = material_weights[material_index];
		if(weight > first_weight)
		{
			second_material = first_material;
			second_weight = first_weight;
			first_material = material_index;
			first_weight = weight;
		}
		else if(weight > second_weight)
		{
			second_material = material_index;
			second_weight = weight;
		}
	}
	vec3 first_color = materialColor(first_material, point, normal);
	if(second_material == 0u)
	{
		return first_color;
	}
	float blend = second_weight / max(first_weight + second_weight, 1e-5);
	return mix(first_color, materialColor(second_material, point, normal), blend);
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
			underwater_pass = material == 4u;
			if(underwater_pass)
			{
				water_entry_color = materialColor(material,
					render_data.camera_altitude.yzw + direction * distance, normal);
			}
			has_previous_sample = true;
			distance += max(step * 0.5, 0.25);
			continue;
		}
		if(underwater_pass)
		{
			const float water_distance = distance - water_entry_distance;
			if(water_distance >= 5.0 || (previous_density > 0.0 && density <= 0.0))
			{
				output_color = vec4(water_entry_color, 1.0);
				return;
			}
			if(material != 4u && density > 0.0)
			{
				float light = 0.32 + 0.68 * max(dot(normalize(-normal), normalize(vec3(0.3, 0.8, 0.4))), 0.0);
				vec3 hit_position = render_data.camera_altitude.yzw + direction * distance;
				vec3 terrain_color = terrainMaterialColor(selected_lod, direction * distance, hit_position, normal) * light;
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
				water_entry_distance = distance;
				water_entry_color = materialColor(material,
					render_data.camera_altitude.yzw + direction * distance, normal);
			}
			else
			{
				float light = 0.32 + 0.68 * max(dot(normalize(-normal), normalize(vec3(0.3, 0.8, 0.4))), 0.0);
				vec3 hit_position = render_data.camera_altitude.yzw + direction * distance;
				output_color = vec4(terrainMaterialColor(selected_lod, direction * distance, hit_position, normal) * light, 1.0);
				return;
			}
		}
		previous_density = density;
		distance += max(step * 0.5, 0.25);
	}
	output_color = vec4(0.01, 0.02, 0.04, 1.0);
}
