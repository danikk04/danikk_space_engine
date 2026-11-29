in vec2 ray_ndc;
out vec4 out_color;

layout(location = 5) uniform mat4 projection;
layout(location = 11) uniform vec3 ray_forward;
layout(location = 12) uniform vec3 ray_right;
layout(location = 13) uniform vec3 ray_up;
layout(location = 15) uniform float near_clip;
layout(location = 16) uniform float far_clip;
layout(location = 17) uniform vec3 material_colors[8];
layout(location = 25) uniform vec4 lod_windows[16];
layout(location = 57) uniform int lod_states[16];
layout(location = 89) uniform int first_raycast_lod;
layout(location = 90) uniform int lod_count;
layout(location = 91) uniform vec3 lod_minimums[16];
layout(location = 123) uniform vec3 lod_maximums[16];
layout(location = 155) uniform float terrain_ray_distance;
layout(location = 156) uniform vec4 sea_sphere;
layout(location = 157) uniform float camera_sea_altitude;
layout(location = 158) uniform vec4 global_window;
layout(location = 159) uniform vec3 global_shell;
layout(location = 160) uniform dvec3 global_camera_position;

layout(binding = 0) uniform sampler3D density_atlas;
layout(binding = 1) uniform usampler3D material_atlas;
layout(binding = 2) uniform sampler2D material_textures[8];
layout(binding = 10) uniform sampler3D global_relief;

// Layout shared with ScalarFieldPlanetRenderSystem. Origins are in local sample units.
const int cells_per_lod = 16;
const int samples_per_lod = cells_per_lod + 1;
const float transition_cells = 1.0;
const int empty_density = 1;
const int mixed_density = 3;
// The longest chord is the diagonal of 16 cells, sampled every half cell.
const int maximum_steps = 56;
// The 256-sample cube has 255 cells per axis.
const int maximum_global_steps = 884;
const float water_trace_distance = 5.0;

vec3 ray_radial_up;
float ray_sea_altitude;
float ray_global_altitude;
vec3 global_sample_origin;

float globalDensity(vec3 ray_offset)
{
	vec3 texel = global_sample_origin + ray_offset / global_window.w;
	float relief = textureLod(global_relief, (texel + 0.5) / vec3(textureSize(global_relief, 0)), 0.0).r * global_window.w;
	float reference_radius = global_shell.x;
	vec3 position = ray_radial_up * (reference_radius + ray_global_altitude) + ray_offset;
	return (reference_radius - length(position)) + relief;
}

vec3 lodPosition(int lod, vec3 ray_offset)
{
	return lod_windows[lod].xyz + ray_offset / lod_windows[lod].w;
}

float rawDensity(int lod, vec3 position)
{
	vec3 texel = clamp(position, vec3(0.0), vec3(cells_per_lod));
	texel.z += float(lod * samples_per_lod);
	return textureLod(density_atlas, (texel + 0.5) / vec3(textureSize(density_atlas, 0)), 0.0).r * lod_windows[lod].w;
}

float transitionWeight(int lod, vec3 position)
{
	vec3 edge_distance = min(position - lod_minimums[lod], lod_maximums[lod] - position);
	float distance = min(edge_distance.x, min(edge_distance.y, edge_distance.z));
	return 1.0 - smoothstep(0.0, transition_cells, distance);
}

float densityAt(int lod, int parent, vec3 ray_offset)
{
	if(lod == lod_count)
	{
		return globalDensity(ray_offset);
	}
	vec3 position = lodPosition(lod, ray_offset);
	float density = rawDensity(lod, position);
	float weight = transitionWeight(lod, position);
	if(weight > 0.0)
	{
		float parent_density = parent == lod_count ? globalDensity(ray_offset) : rawDensity(parent, lodPosition(parent, ray_offset));
		density = mix(density, parent_density, weight);
	}
	return density;
}

int nextReadyLod(int lod)
{
	for(int next = lod + 1; next < lod_count; ++next)
	{
		if(lod_states[next] != 0)
		{
			return next;
		}
	}
	return lod_count;
}

float exitDistance(int lod, vec3 direction, float inset)
{
	vec3 origin = lod_windows[lod].xyz;
	vec3 edge = mix(lod_minimums[lod] + inset, lod_maximums[lod] - inset, greaterThan(direction, vec3(0.0)));
	vec3 relative_edge = abs(edge - origin);
	vec3 distances = mix(relative_edge / max(abs(direction), vec3(1e-7)), vec3(1e30), lessThan(abs(direction), vec3(1e-7)));
	return min(distances.x, min(distances.y, distances.z)) * lod_windows[lod].w;
}

bool findSurface(int lod, int parent, vec3 direction, float start, float end, out float hit_distance)
{
	bool global = lod == lod_count;
	float ray_step = (global ? global_window.w : lod_windows[lod].w) * 0.5;
	int step_count = global ? maximum_global_steps : maximum_steps;
	float previous_distance = start;
	bool previous_solid = densityAt(lod, parent, direction * start) >= 0.0;
	for(int step_index = 1; step_index <= step_count; ++step_index)
	{
		float distance = min(start + float(step_index) * ray_step, end);
		bool solid = densityAt(lod, parent, direction * distance) >= 0.0;
		if(solid != previous_solid)
		{
			float low = previous_distance;
			float high = distance;
			// Coarse windows need more iterations to resolve the shoreline.
			for(int refinement = 0; refinement < 16 && high - low > 0.005; ++refinement)
			{
				float middle = low + (high - low) * 0.5;
				if(middle == low || middle == high)
				{
					break;
				}
				bool middle_solid = densityAt(lod, parent, direction * middle) >= 0.0;
				if(middle_solid == previous_solid)
				{
					low = middle;
				}
				else
				{
					high = middle;
				}
			}
			hit_distance = (low + high) * 0.5;
			return true;
		}
		if(distance >= end)
		{
			break;
		}
		previous_distance = distance;
	}
	return false;
}

vec3 surfaceNormal(int lod, int parent, vec3 position, vec3 direction)
{
	float delta = (lod == lod_count ? global_window.w : lod_windows[lod].w) * 0.5;
	vec3 dx = vec3(delta, 0.0, 0.0);
	vec3 dy = vec3(0.0, delta, 0.0);
	vec3 dz = vec3(0.0, 0.0, delta);
	// Density is positive on the solid side, so the outward normal opposes the gradient.
	vec3 outward = vec3(densityAt(lod, parent, position - dx) - densityAt(lod, parent, position + dx),
		densityAt(lod, parent, position - dy) - densityAt(lod, parent, position + dy),
		densityAt(lod, parent, position - dz) - densityAt(lod, parent, position + dz));
	return dot(outward, outward) > 1e-10 ? normalize(outward) : -direction;
}

uint surfaceMaterial(int lod, vec3 position)
{
	position = clamp(position, vec3(0.0), vec3(cells_per_lod));
	ivec3 cell = min(ivec3(position), ivec3(cells_per_lod - 1));
	ivec3 first_texel = cell + ivec3(0, 0, lod * samples_per_lod);
	uint nearest_material = 0u;
	float nearest_distance = 4.0;
	for(int corner = 0; corner < 8; ++corner)
	{
		ivec3 offset = ivec3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
		uint id = texelFetch(material_atlas, first_texel + offset, 0).r;
		vec3 delta = position - vec3(cell + offset);
		float distance = dot(delta, delta);
		if(id != 0u && distance < nearest_distance)
		{
			nearest_material = id;
			nearest_distance = distance;
		}
	}
	return nearest_material;
}

vec3 sampleMaterialTexture(uint material, vec2 coordinates)
{
	// Sampler-array indices must be uniform. Each branch selects a constant index.
	switch(material)
	{
		case 1u: return textureLod(material_textures[1], coordinates, 0.0).rgb;
		case 2u: return textureLod(material_textures[2], coordinates, 0.0).rgb;
		case 3u: return textureLod(material_textures[3], coordinates, 0.0).rgb;
		case 4u: return textureLod(material_textures[4], coordinates, 0.0).rgb;
		case 5u: return textureLod(material_textures[5], coordinates, 0.0).rgb;
		case 7u: return textureLod(material_textures[7], coordinates, 0.0).rgb;
		default: return vec3(1.0);
	}
}

vec2 textureCoordinates(vec3 position, vec3 normal)
{
	vec3 weights = abs(normal);
	if(weights.x >= weights.y && weights.x >= weights.z)
	{
		return position.zy;
	}
	if(weights.y >= weights.z)
	{
		return position.xz;
	}
	return position.xy;
}

bool intersectSphere(vec3 direction, float radius, float altitude, out vec2 interval)
{
	float b = (radius + altitude) * dot(ray_radial_up, direction);
	// Using altitude avoids subtracting two nearly equal squared planetary radii.
	float c = altitude * (2.0 * radius + altitude);
	float discriminant = b * b - c;
	if(discriminant <= 0.0)
	{
		return false;
	}
	float root = sqrt(discriminant);
	float distance = -b - (b >= 0.0 ? root : -root);
	float other_distance = c / distance;
	interval = vec2(min(distance, other_distance), max(distance, other_distance));
	return true;
}

bool findGlobalSurface(vec3 direction, float start, float end, out float hit_distance)
{
	float reference_radius = global_shell.x;
	float shell_half_width = global_shell.y;
	float altitude = ray_global_altitude;
	vec2 outer;
	if(!intersectSphere(direction, reference_radius + shell_half_width, altitude - shell_half_width, outer))
	{
		return false;
	}
	start = max(start, outer.x);
	end = min(end, outer.y);
	if(start >= end)
	{
		return false;
	}

	// The shell includes the procedural relief and the interpolation footprint.
	// Every sample inside its inner sphere is solid.
	vec2 inner;
	if(reference_radius > shell_half_width && intersectSphere(direction, reference_radius - shell_half_width, altitude + shell_half_width, inner))
	{
		float first_end = min(end, inner.x);
		if(start < first_end && findSurface(lod_count, lod_count, direction, start, first_end, hit_distance))
		{
			return true;
		}
		start = max(start, inner.y);
	}
	return start < end && findSurface(lod_count, lod_count, direction, start, end, hit_distance);
}

bool findTerrain(vec3 direction, float start, float maximum_distance, out float hit_distance, out int hit_lod, out int hit_parent)
{
	for(int lod = first_raycast_lod; lod < lod_count && start < maximum_distance; )
	{
		int parent = nextReadyLod(lod);
		float end = min(exitDistance(lod, direction, 0.0), maximum_distance);
		float trace_start = start;
		if(lod_states[lod] != mixed_density)
		{
			if(parent < lod_count && lod_states[lod] == lod_states[parent])
			{
				start = max(start, end);
				lod = parent;
				continue;
			}
			vec3 origin = lod_windows[lod].xyz;
			if(all(greaterThanEqual(origin, lod_minimums[lod] + transition_cells))
				&& all(lessThanEqual(origin, lod_maximums[lod] - transition_cells)))
			{
				trace_start = max(trace_start, exitDistance(lod, direction, transition_cells));
			}
		}
		if(trace_start < end && findSurface(lod, parent, direction, trace_start, end, hit_distance))
		{
			hit_lod = lod;
			hit_parent = parent;
			return true;
		}
		start = max(start, end);
		lod = parent;
	}
	hit_lod = lod_count;
	hit_parent = lod_count;
	return findGlobalSurface(direction, start, maximum_distance, hit_distance);
}

vec3 globalTerrainColor(vec3 position, vec3 normal)
{
	vec3 planet_position = ray_radial_up * (sea_sphere.w + ray_sea_altitude) + position;
	if(length(planet_position) < sea_sphere.w)
	{
		return material_colors[7];
	}
	float slope = 1.0 - dot(normalize(planet_position), normal);
	return mix(material_colors[1], material_colors[2], smoothstep(0.08, 0.35, slope));
}

vec3 localTerrainColor(int hit_lod, int hit_parent, vec3 position, vec3 normal)
{
	vec3 local_position = lodPosition(hit_lod, position);
	uint material = surfaceMaterial(hit_lod, local_position);
	float transition = transitionWeight(hit_lod, local_position);
	if(hit_parent < lod_count && (material == 0u || transition > 0.5))
	{
		uint coarse_material = surfaceMaterial(hit_parent, lodPosition(hit_parent, position));
		material = coarse_material != 0u ? coarse_material : material;
	}
	material = material != 0u ? material : 2u;
	vec2 uv = textureCoordinates(local_position * lod_windows[hit_lod].w, normal);
	vec3 surface_color = sampleMaterialTexture(material, uv) * material_colors[material];
	if(hit_parent == lod_count && transition > 0.0)
	{
		surface_color = mix(surface_color, globalTerrainColor(position, normal), transition);
	}
	return surface_color;
}

vec3 shadeTerrain(int hit_lod, int hit_parent, vec3 position, vec3 direction)
{
	vec3 normal = surfaceNormal(hit_lod, hit_parent, position, direction);
	vec3 surface_color = hit_lod == lod_count ? globalTerrainColor(position, normal) : localTerrainColor(hit_lod, hit_parent, position, normal);
	vec3 camera_right = normalize(ray_right);
	vec3 camera_up = normalize(ray_up);
	vec3 view_normal = vec3(dot(normal, camera_right), dot(normal, camera_up), -dot(normal, ray_forward));
	vec3 light_direction = normalize(vec3(-0.4, 0.7, 0.6));
	float brightness = 0.25 + 0.75 * max(dot(view_normal, light_direction), 0.0);
	return surface_color * brightness;
}

float seaAltitudeAt(vec3 offset)
{
	float radius = sea_sphere.w;
	float altitude = ray_sea_altitude;
	float camera_radius = radius + altitude;
	float squared_difference = altitude * (radius + camera_radius)
		+ 2.0 * camera_radius * dot(ray_radial_up, offset) + dot(offset, offset);
	return squared_difference / (length(ray_radial_up * camera_radius + offset) + radius);
}

vec3 shadeWater(vec3 direction, float distance)
{
	vec3 normal = normalize(ray_radial_up * (sea_sphere.w + ray_sea_altitude) + direction * distance);
	vec3 deep_color = vec3(0.025, 0.13, 0.28);
	float grazing = pow(1.0 - clamp(abs(dot(normal, direction)), 0.0, 1.0), 5.0);
	return mix(deep_color, vec3(0.29, 0.46, 0.65), grazing * 0.65);
}

float waterTransmission(float path_length)
{
	return 0.5 * clamp(1.0 - path_length / water_trace_distance, 0.0, 1.0);
}

void main()
{
	vec3 direction = normalize(ray_forward + ray_ndc.x * ray_right + ray_ndc.y * ray_up);
	float forward_fraction = dot(direction, ray_forward);
	float start = near_clip / forward_fraction;
	float maximum_distance = max(far_clip / forward_fraction, terrain_ray_distance);
	ray_radial_up = sea_sphere.xyz;
	ray_sea_altitude = camera_sea_altitude;
	ray_global_altitude = global_shell.z;
	global_sample_origin = global_window.xyz;
	double ray_base_distance = 0.0;
	float local_reach = sqrt(3.0) * float(cells_per_lod) * exp2(float(lod_count - 1));
	bool distant = global_shell.z > max(local_reach, far_clip / forward_fraction) + global_shell.y;
	if(distant && first_raycast_lod < lod_count)
	{
		// An edit can produce local terrain beyond the procedural shell.
		for(int lod = first_raycast_lod; lod < lod_count; lod = nextReadyLod(lod))
		{
			if(lod_states[lod] != empty_density)
			{
				distant = false;
				break;
			}
		}
	}
	if(distant)
	{
		// Rebase once before marching so the sea and terrain hits retain independent depths.
		dvec3 precise_direction = normalize(dvec3(direction));
		double closest_distance = -dot(global_camera_position, precise_direction);
		double outer_radius = double(global_shell.x) + double(global_shell.y);
		dvec3 closest_position = global_camera_position + precise_direction * closest_distance;
		if(closest_distance <= 0.0 || dot(closest_position, closest_position) > outer_radius * outer_radius)
		{
			discard;
		}
		ray_base_distance = closest_distance - outer_radius;
		dvec3 ray_origin = closest_position - precise_direction * outer_radius;
		double origin_radius = length(ray_origin);
		ray_radial_up = vec3(ray_origin / origin_radius);
		ray_global_altitude = float(origin_radius - double(global_shell.x));
		ray_sea_altitude = float(origin_radius - double(sea_sphere.w));
		global_sample_origin = vec3(ray_origin / double(global_window.w) + (dvec3(textureSize(global_relief, 0)) - 1.0) * 0.5);
		start = max(0.0, float(double(start) - ray_base_distance));
		maximum_distance = float(2.0 * outer_radius);
	}
	vec2 sea_interval;
	bool water_hit = intersectSphere(direction, sea_sphere.w, ray_sea_altitude, sea_interval)
		&& sea_interval.y > start && sea_interval.x <= maximum_distance;
	float water_entry = maximum_distance;
	float water_exit = maximum_distance;
	if(water_hit)
	{
		water_entry = max(0.0, sea_interval.x);
		water_exit = sea_interval.y;
	}
	bool underwater = water_hit && water_entry <= start;

	// Stop only after five metres in water. A shorter crossing leaves the rest of the ray in air.
	float water_cutoff = water_entry + water_trace_distance;
	float terrain_limit = water_hit && water_cutoff <= water_exit ? min(maximum_distance, water_cutoff) : maximum_distance;
	float ground_distance;
	int hit_lod;
	int hit_parent;
	bool ground_hit;
	if(distant)
	{
		hit_lod = lod_count;
		hit_parent = lod_count;
		ground_hit = findGlobalSurface(direction, start, terrain_limit, ground_distance);
	}
	else
	{
		ground_hit = findTerrain(direction, start, terrain_limit, ground_distance, hit_lod, hit_parent);
	}
	vec3 color;
	float opacity = 1.0;
	float hit_distance;
	if(ground_hit && (!water_hit || ground_distance < water_entry))
	{
		hit_distance = ground_distance;
		color = shadeTerrain(hit_lod, hit_parent, direction * ground_distance, direction);
		if(water_hit)
		{
			float shore = 1.0 - smoothstep(0.0, 0.15, seaAltitudeAt(direction * ground_distance));
			if(shore > 0.0)
			{
				color = mix(color, shadeWater(direction, water_entry), 0.5 * shore);
			}
		}
	}
	else if(water_hit)
	{
		hit_distance = underwater ? min(water_exit, terrain_limit) : water_entry;
		vec3 water_color = underwater ? vec3(0.025, 0.13, 0.20) : shadeWater(direction, water_entry);
		color = water_color;
		if(ground_hit)
		{
			float path_length = min(ground_distance, water_exit) - water_entry;
			float transmission = waterTransmission(path_length);
			if(transmission > 0.0)
			{
				vec3 surface_color = shadeTerrain(hit_lod, hit_parent, direction * ground_distance, direction);
				color = mix(water_color, surface_color, transmission);
			}
			if(underwater)
			{
				hit_distance = min(hit_distance, ground_distance);
			}
		}
		else if(water_exit <= terrain_limit)
		{
			opacity -= waterTransmission(water_exit - water_entry);
		}
	}
	else
	{
		discard;
	}
	out_color = vec4(color, opacity);
	float view_depth = float(ray_base_distance + double(hit_distance)) * forward_fraction;
	if(view_depth >= far_clip)
	{
		gl_FragDepth = 1.0;
		return;
	}
	vec4 clip = projection * vec4(0.0, 0.0, -view_depth, 1.0);
	gl_FragDepth = clamp(clip.z / clip.w * 0.5 + 0.5, 0.0, 1.0);
}
