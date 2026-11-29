in vec2 ray_ndc;
out vec4 out_color;

layout(location = 5) uniform mat4 projection;
layout(location = 11) uniform vec3 ray_forward;
layout(location = 12) uniform vec3 ray_right;
layout(location = 13) uniform vec3 ray_up;
layout(location = 15) uniform float near_clip;
layout(location = 16) uniform float far_clip;
layout(location = 17) uniform vec3 material_colors[8];
layout(location = 25) uniform vec4 lod_windows[32];
layout(location = 57) uniform int lod_states[32];
layout(location = 89) uniform int first_raycast_lod;
layout(location = 90) uniform int lod_count;
layout(location = 91) uniform vec3 lod_minimums[32];
layout(location = 123) uniform vec3 lod_maximums[32];
layout(location = 155) uniform float terrain_ray_distance;

layout(binding = 0) uniform sampler3D density_atlas;
layout(binding = 1) uniform usampler3D material_atlas;
layout(binding = 2) uniform sampler2D material_textures[8];

// Layout shared with ScalarFieldPlanetRenderSystem. Origins are in local sample units.
const int cells_per_lod = 16;
const int samples_per_lod = cells_per_lod + 1;
const float transition_cells = 1.0;
const int mixed_density = 3;
// The longest chord is the diagonal of 16 cells, sampled every half cell.
const int maximum_steps = 56;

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
	vec3 position = lodPosition(lod, ray_offset);
	float density = rawDensity(lod, position);
	if(parent < lod_count)
	{
		float weight = transitionWeight(lod, position);
		if(weight > 0.0)
		{
			density = mix(density, rawDensity(parent, lodPosition(parent, ray_offset)), weight);
		}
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
	float ray_step = lod_windows[lod].w * 0.5;
	float previous_distance = start;
	bool previous_solid = densityAt(lod, parent, direction * start) >= 0.0;
	for(int step_index = 1; step_index <= maximum_steps; ++step_index)
	{
		float distance = min(start + float(step_index) * ray_step, end);
		bool solid = densityAt(lod, parent, direction * distance) >= 0.0;
		if(solid != previous_solid)
		{
			float low = previous_distance;
			float high = distance;
			for(int refinement = 0; refinement < 8; ++refinement)
			{
				float middle = (low + high) * 0.5;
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
	float delta = lod_windows[lod].w * 0.5;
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

void main()
{
	vec3 direction = normalize(ray_forward + ray_ndc.x * ray_right + ray_ndc.y * ray_up);
	float forward_fraction = dot(direction, ray_forward);
	float start = near_clip / forward_fraction;
	float maximum_distance = max(far_clip / forward_fraction, terrain_ray_distance);
	float hit_distance = 0.0;
	int hit_lod = lod_count;
	int hit_parent = lod_count;
	for(int lod = first_raycast_lod; lod < lod_count && start < maximum_distance; )
	{
		int parent = nextReadyLod(lod);
		float end = min(exitDistance(lod, direction, 0.0), maximum_distance);
		float trace_start = start;
		if(lod_states[lod] != mixed_density)
		{
			if(parent == lod_count || lod_states[lod] == lod_states[parent])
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
			break;
		}
		start = max(start, end);
		lod = parent;
	}
	if(hit_lod == lod_count)
	{
		discard;
	}

	vec3 position = direction * hit_distance;
	vec3 local_position = lodPosition(hit_lod, position);
	vec3 normal = surfaceNormal(hit_lod, hit_parent, position, direction);
	uint material = surfaceMaterial(hit_lod, local_position);
	if(hit_parent < lod_count && (material == 0u || transitionWeight(hit_lod, local_position) > 0.5))
	{
		uint coarse_material = surfaceMaterial(hit_parent, lodPosition(hit_parent, position));
		material = coarse_material != 0u ? coarse_material : material;
	}
	material = material != 0u ? material : 2u;
	vec2 uv = textureCoordinates(local_position * lod_windows[hit_lod].w, normal);
	vec3 surface_color = sampleMaterialTexture(material, uv) * material_colors[material];
	vec3 camera_right = normalize(ray_right);
	vec3 camera_up = normalize(ray_up);
	vec3 view_normal = vec3(dot(normal, camera_right), dot(normal, camera_up), -dot(normal, ray_forward));
	vec3 light_direction = normalize(vec3(-0.4, 0.7, 0.6));
	float brightness = 0.25 + 0.75 * max(dot(view_normal, light_direction), 0.0);
	out_color = vec4(surface_color * brightness, 1.0);

	float view_depth = hit_distance * forward_fraction;
	if(view_depth >= far_clip)
	{
		gl_FragDepth = 1.0;
		return;
	}
	vec4 clip = projection * vec4(0.0, 0.0, -view_depth, 1.0);
	gl_FragDepth = clamp(clip.z / clip.w * 0.5 + 0.5, 0.0, 1.0);
}
