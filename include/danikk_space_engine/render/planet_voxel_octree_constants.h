#pragma once

#include <cstddef>

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	namespace planet_voxel_octree
	{
		// Первичные константы: размеры и параметры генерации.
		inline constexpr uint32 window_voxels_per_axis = 512; ///< Число вокселей вдоль стороны окна отрисовки.
		inline constexpr uint32 atlas_extent = 256; ///< Размер стороны атласа ветвей и воксельных данных.
		inline constexpr uint32 chunk_voxels_per_axis = 4; ///< Число вокселей вдоль стороны чанка.
		inline constexpr uint32 chunk_tree_levels = 4; ///< Число уровней дерева координат чанков.
		inline constexpr size_t gpu_voxel_byte_count = 4; ///< Число байтов GPU-представления одного вокселя.
		inline constexpr double voxel_size = 0.5; ///< Размер стороны вокселя в метрах.
		inline constexpr double terrain_edit_invalidation_radius = 16.0; ///< Радиус сброса чанков после правки ландшафта в метрах.
		inline constexpr uint32 target_refresh_tick_period = 10; ///< Число тиков между обновлениями цели генерации.
		inline constexpr uint32 frontier_local_voxel_bit_count = 6; ///< Число бит для координат вокселя внутри чанка.
		inline constexpr float voxel_color_noise_weights[4] = {0.42f, 0.30f, 0.19f, 0.09f}; ///< Веса октав шума цвета вокселя.
		inline constexpr float voxel_color_noise_frequencies[4] = {2.0f, 0.5f, 0.125f, 0.03125f}; ///< Частоты октав шума цвета вокселя.

		// Вторичные константы: размеры, вычисляемые из первичных параметров.
		inline constexpr uint32 chunks_per_atlas_axis = atlas_extent / chunk_voxels_per_axis; ///< Число чанков вдоль стороны атласа.
		inline constexpr uint32 node_child_count = chunk_voxels_per_axis * chunk_voxels_per_axis
			* chunk_voxels_per_axis; ///< Число дочерних ячеек в узле дерева 4x4x4.
		inline constexpr uint32 atlas_chunk_count = chunks_per_atlas_axis * chunks_per_atlas_axis
			* chunks_per_atlas_axis; ///< Максимальное число чанков в атласе.
		inline constexpr uint32 chunks_per_window_axis = window_voxels_per_axis / chunk_voxels_per_axis; ///< Число чанков вдоль стороны окна.
		inline constexpr size_t chunk_voxel_count = static_cast<size_t>(chunk_voxels_per_axis)
			* chunk_voxels_per_axis * chunk_voxels_per_axis; ///< Число вокселей в чанке.
		inline constexpr uint32 index_atlas_extent = atlas_extent; ///< Размер стороны атласа индексов.
		inline constexpr uint32 index_atlas_value_count = index_atlas_extent * index_atlas_extent
			* index_atlas_extent; ///< Число ячеек в атласе индексов.
		inline constexpr uint32 max_node_count = index_atlas_value_count / node_child_count; ///< Число узлов, помещающихся в атлас индексов.
		inline constexpr uint32 max_cached_chunk_count = atlas_chunk_count; ///< Максимальное число чанков в кэше.
		inline constexpr double render_window_size = voxel_size * window_voxels_per_axis; ///< Сторона окна отрисовки в метрах.
		inline constexpr double generation_window_size = render_window_size * 2.0; ///< Сторона окна генерации в метрах.
		inline constexpr double generation_window_half_size = generation_window_size * 0.5; ///< Половина стороны окна генерации в метрах.
		inline constexpr double render_window_reanchor_distance = render_window_size / 8.0; ///< Шаг перемещения начала окна отрисовки в метрах.
		inline constexpr double chunk_world_size = voxel_size * chunk_voxels_per_axis; ///< Сторона чанка в метрах.
		inline constexpr float target_raycast_max_distance = static_cast<float>(generation_window_size); ///< Максимальная дистанция луча выбора цели генерации в метрах.
		inline constexpr size_t root_lookup_capacity = max_cached_chunk_count * 2; ///< Размер хеш-таблицы корней дерева чанков.
		inline constexpr uint32 root_lookup_mask = static_cast<uint32>(root_lookup_capacity - 1); ///< Маска для циклической адресации таблицы корней.
		inline constexpr uint32 root_chunk_span = 1u << (chunk_tree_levels * 2); ///< Число чанков вдоль стороны области одного корня.
		inline constexpr uint32 invalid_index = UINT32_MAX; ///< Маркер отсутствующего индекса узла или чанка.
		inline constexpr uint32 leaf_index_bit = 0x80000000u; ///< Бит, помечающий индекс листа в дочерней ссылке.
		inline constexpr uint32 node_capacity = max_node_count / 4; ///< Фиксированная вместимость CPU-хранилища узлов.
		inline constexpr size_t invalid_chunk_index = static_cast<size_t>(-1); ///< Маркер отсутствующего CPU-индекса чанка.
		inline constexpr size_t invalid_chunk_cache_index = invalid_chunk_index; ///< Маркер отсутствующего индекса в кэше генератора.
		inline constexpr size_t frontier_root_lookup_capacity = root_lookup_capacity; ///< Размер хеш-таблицы корней фронтира генерации.
		inline constexpr size_t frontier_root_lookup_mask = frontier_root_lookup_capacity - 1; ///< Маска циклической адресации таблицы фронтира.
		inline constexpr uint32 frontier_root_chunk_span = root_chunk_span; ///< Сторона области корня фронтира в чанках.
		inline constexpr uint32 frontier_child_path_bit_count = chunk_tree_levels * 6; ///< Число бит пути по узлам дерева для координаты чанка.
	}
}
