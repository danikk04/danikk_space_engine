in vec2 ray_ndc;
out vec4 out_color;

layout(location = 5) uniform mat4 projection;
layout(location = 10) uniform vec3 ray_origin;
layout(location = 11) uniform vec3 ray_forward;
layout(location = 12) uniform vec3 ray_right;
layout(location = 13) uniform vec3 ray_up;
layout(location = 14) uniform ivec3 first_slot;
layout(location = 15) uniform float near_clip;
layout(location = 16) uniform float far_clip;
layout(location = 17) uniform vec3 material_colors[8];

layout(binding = 0) uniform sampler3D density_atlas;
layout(binding = 1) uniform usampler3D material_atlas;
layout(binding = 2) uniform sampler2D material_textures[8];

const int chunks_per_axis = 3;
const int cells_per_chunk = 32;
const int samples_per_chunk = cells_per_chunk + 1;
const int atlas_side = chunks_per_axis * samples_per_chunk;
const int window_side = chunks_per_axis * cells_per_chunk;
const float ray_step = 0.5;
const int maximum_steps = 336;

ivec3 chunkSlot(ivec3 chunk)
{
	return (first_slot + chunk) % chunks_per_axis;
}

float densityAt(vec3 position)
{
	vec3 local_position = clamp(position, vec3(0.0), vec3(window_side));
	ivec3 chunk = min(ivec3(local_position) / cells_per_chunk, ivec3(chunks_per_axis - 1));
	vec3 sample_position = clamp(local_position - vec3(chunk * cells_per_chunk), vec3(0.0), vec3(cells_per_chunk));
	vec3 texel = vec3(chunkSlot(chunk) * samples_per_chunk) + sample_position;
	// Each lattice point is at a texel center, including the samples on both faces of a chunk.
	return textureLod(density_atlas, (texel + 0.5) / float(atlas_side), 0.0).r;
}

bool intersectWindow(vec3 direction, inout float start, inout float end)
{
	for(int axis = 0; axis < 3; ++axis)
	{
		if(abs(direction[axis]) <= 1e-7)
		{
			if(ray_origin[axis] < 0.0 || ray_origin[axis] > float(window_side))
			{
				return false;
			}
		}
		else
		{
			float t0 = -ray_origin[axis] / direction[axis];
			float t1 = (float(window_side) - ray_origin[axis]) / direction[axis];
			start = max(start, min(t0, t1));
			end = min(end, max(t0, t1));
		}
		if(end < start)
		{
			return false;
		}
	}
	return true;
}

bool findSurface(vec3 direction, float start, float end, out float hit_distance)
{
	float previous_distance = start;
	bool previous_solid = densityAt(ray_origin + direction * start) >= 0.0;
	for(int step_index = 1; step_index <= maximum_steps; ++step_index)
	{
		float distance = min(start + float(step_index) * ray_step, end);
		bool solid = densityAt(ray_origin + direction * distance) >= 0.0;
		if(solid != previous_solid)
		{
			float low = previous_distance;
			float high = distance;
			for(int refinement = 0; refinement < 8; ++refinement)
			{
				float middle = (low + high) * 0.5;
				bool middle_solid = densityAt(ray_origin + direction * middle) >= 0.0;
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

vec3 surfaceNormal(vec3 position, vec3 direction)
{
	const vec3 dx = vec3(0.5, 0.0, 0.0);
	const vec3 dy = vec3(0.0, 0.5, 0.0);
	const vec3 dz = vec3(0.0, 0.0, 0.5);
	// Density is positive on the solid side, so the outward normal opposes the gradient.
	vec3 outward = vec3(densityAt(position - dx) - densityAt(position + dx),
		densityAt(position - dy) - densityAt(position + dy),
		densityAt(position - dz) - densityAt(position + dz));
	return dot(outward, outward) > 1e-10 ? normalize(outward) : -direction;
}

uint surfaceMaterial(vec3 position)
{
	ivec3 cell = clamp(ivec3(floor(position)), ivec3(0), ivec3(window_side - 1));
	ivec3 chunk = cell / cells_per_chunk;
	ivec3 first_texel = chunkSlot(chunk) * samples_per_chunk + cell - chunk * cells_per_chunk;
	uint nearest_material = 2u;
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
	float end = far_clip / forward_fraction;
	if(!intersectWindow(direction, start, end))
	{
		discard;
	}
	float hit_distance;
	if(!findSurface(direction, start, end, hit_distance))
	{
		discard;
	}

	vec3 position = ray_origin + direction * hit_distance;
	vec3 normal = surfaceNormal(position, direction);
	uint material = surfaceMaterial(position);
	vec3 surface_color = sampleMaterialTexture(material, textureCoordinates(position, normal)) * material_colors[material];
	vec3 camera_right = normalize(ray_right);
	vec3 camera_up = normalize(ray_up);
	vec3 view_normal = vec3(dot(normal, camera_right), dot(normal, camera_up), -dot(normal, ray_forward));
	vec3 light_direction = normalize(vec3(-0.4, 0.7, 0.6));
	float brightness = 0.25 + 0.75 * max(dot(view_normal, light_direction), 0.0);
	out_color = vec4(surface_color * brightness, 1.0);

	float view_depth = hit_distance * forward_fraction;
	vec4 clip = projection * vec4(0.0, 0.0, -view_depth, 1.0);
	gl_FragDepth = clamp(clip.z / clip.w * 0.5 + 0.5, 0.0, 1.0);
}
