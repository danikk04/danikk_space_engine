#pragma once

#include <cstddef>
#include <cstdint>
#include <cassert>
#include <cmath>
#include <type_traits>

#include <danikk_framework/array.h>
#include <danikk_framework/dynamic_sparse_array.h>
#include <danikk_framework/glm.h>

namespace danikk_space_engine
{
	/** @brief Child links for one cell in a 3D octree. */
	template<typename node_index_t = std::uint32_t>
	struct OctreeNode
	{
		/** @brief Sentinel used for missing child and root indices. */
		static constexpr node_index_t invalid_node_index = static_cast<node_index_t>(-1);

		/** @brief Indices of the eight child nodes, or invalid_node_index for an absent child. */
		node_index_t child_indices[8] = {
			invalid_node_index, invalid_node_index, invalid_node_index, invalid_node_index,
			invalid_node_index, invalid_node_index, invalid_node_index, invalid_node_index};
		/** @brief Whether any child octant has been allocated. */
		bool hasChildren() const
		{
			for(node_index_t child_node_index : child_indices)
			{
				if(child_node_index != invalid_node_index)
				{
					return true;
				}
			}
			return false;
		}
	};

	/** @brief Sparse node storage and topology addressed by node indices. */
	template<typename node_t, typename node_index_t = std::uint32_t>
	class Octree
	{
		static_assert(std::is_base_of_v<OctreeNode<node_index_t>, node_t>,
			"Octree node types must derive from OctreeNode<node_index_t>");

	public:
		using Node = node_t;
		using NodeIndex = node_index_t;
		static constexpr NodeIndex invalid_node_index = OctreeNode<NodeIndex>::invalid_node_index;
		static constexpr std::size_t maximum_iterator_depth = 128;

		/** @brief Depth-first iterator over allocated nodes, carrying depth in its traversal stack. */
		class Iterator
		{
			struct Frame
			{
				NodeIndex node_index = invalid_node_index;
				std::uint32_t depth = 0;
				std::uint8_t next_child_index = 0;
			};

			const Octree* tree = nullptr;
			danikk_framework::Array<Frame, maximum_iterator_depth> frames;

			void seekNext()
			{
				while(frames.size() > 0)
				{
					Frame& frame = frames.last();
					const Node& node = tree->nodes[frame.node_index];
					while(frame.next_child_index < 8)
					{
						const NodeIndex child_node_index = node.child_indices[frame.next_child_index++];
						if(child_node_index == invalid_node_index || !tree->nodes.isOccupied(child_node_index))
						{
							continue;
						}
						Frame child_frame;
						child_frame.node_index = child_node_index;
						child_frame.depth = frame.depth + 1;
						if(frames.size() >= frames.capacity())
						{
							frames.clear();
							return;
						}
						frames.push(child_frame);
						return;
					}
					frames.pop();
				}
			}

		public:
			Iterator() = default;

			explicit Iterator(const Octree* tree, bool is_end) : tree(tree)
			{
				if(!is_end && tree != nullptr && tree->root_index != invalid_node_index
					&& tree->nodes.isOccupied(tree->root_index))
				{
					Frame root_frame;
					root_frame.node_index = tree->root_index;
					frames.push(root_frame);
				}
			}

			NodeIndex operator*() const
			{
				const std::size_t frame_count = frames.size();
				if(frame_count == 0)
				{
					return invalid_node_index;
				}
				return frames.data()[frame_count - 1].node_index;
			}

			/** @brief Returns the parent slot index, or the invalid index for the root. */
			NodeIndex parentIndex() const
			{
				if(frames.size() < 2)
				{
					return invalid_node_index;
				}
				return frames.data()[frames.size() - 2].node_index;
			}

			/** @brief Returns the current node's octant in its parent, or 8 for the root. */
			std::uint8_t childOctantIndex() const
			{
				if(frames.size() < 2)
				{
					return 8;
				}
				const Node& parent_node = tree->nodes[parentIndex()];
				const NodeIndex current_node_index = operator*();
				for(std::uint8_t child_index = 0; child_index < 8; ++child_index)
				{
					if(parent_node.child_indices[child_index] == current_node_index)
					{
						return child_index;
					}
				}
				return 8;
			}

			std::uint32_t depth() const
			{
				const std::size_t frame_count = frames.size();
				if(frame_count == 0)
				{
					return 0;
				}
				return frames.data()[frame_count - 1].depth;
			}

			/** @brief Computes the current cell center from root geometry and octant path. */
			glm::dvec3 center() const
			{
				if(tree == nullptr || frames.isEmpty())
				{
					return glm::dvec3(0.0);
				}
				glm::dvec3 result = tree->root_center;
				const std::size_t frame_count = frames.size();
				for(std::size_t frame_index = 1; frame_index < frame_count; ++frame_index)
				{
					const Frame& parent_frame = frames.data()[frame_index - 1];
					const Node& parent_node = tree->nodes[parent_frame.node_index];
					const NodeIndex child_node_index = frames.data()[frame_index].node_index;
					std::uint8_t child_index = 0;
					for(std::uint8_t candidate_index = 0; candidate_index < 8; ++candidate_index)
					{
						if(parent_node.child_indices[candidate_index] == child_node_index)
						{
							child_index = candidate_index;
							break;
						}
					}
					const double child_half_extent = std::ldexp(tree->root_half_extent,
						-static_cast<int>(frame_index));
					result.x += (child_index & 1) ? child_half_extent : -child_half_extent;
					result.y += (child_index & 2) ? child_half_extent : -child_half_extent;
					result.z += (child_index & 4) ? child_half_extent : -child_half_extent;
				}
				return result;
			}

			const Node& node() const
			{
				const std::size_t frame_count = frames.size();
				assert(frame_count > 0);
				return tree->nodes[frames.data()[frame_count - 1].node_index];
			}

			Iterator& operator++()
			{
				seekNext();
				return *this;
			}

			bool operator==(const Iterator& other) const
			{
				return tree == other.tree && frames.size() == other.frames.size()
					&& (frames.isEmpty() || (frames.last().node_index == other.frames.last().node_index
						&& frames.last().depth == other.frames.last().depth
						&& frames.last().next_child_index == other.frames.last().next_child_index));
			}

			bool operator!=(const Iterator& other) const
			{
				return !(*this == other);
			}

			/** @brief Skips all descendants of the current node and continues at its next sibling. */
			void skipNode()
			{
				if(frames.isEmpty())
				{
					return;
				}
				frames.pop();
				seekNext();
			}

			/** @brief Descends directly to one child and excludes its siblings from this traversal. */
			bool descendToChild(std::uint8_t child_index)
			{
				if(frames.isEmpty() || child_index >= 8)
				{
					return false;
				}
				const NodeIndex child_node_index = node().child_indices[child_index];
				if(child_node_index == invalid_node_index || !tree->nodes.isOccupied(child_node_index))
				{
					return false;
				}
				frames.last().next_child_index = 8;
				Frame child_frame;
				child_frame.node_index = child_node_index;
				child_frame.depth = frames.last().depth + 1;
				if(frames.size() >= frames.capacity())
				{
					return false;
				}
				frames.push(child_frame);
				return true;
			}
		};

		/** @brief Sparse node slots and topology, addressed by stable indices. */
		danikk_framework::DynamicSparseArray<Node> nodes;
		/** @brief Root node index, or invalid_node_index when the tree has no root. */
		NodeIndex root_index = invalid_node_index;
		/** @brief Center of the current root cell, used to reconstruct all node centers. */
		glm::dvec3 root_center = glm::dvec3(0.0);
		/** @brief Half extent of the current root cell, used to reconstruct all node bounds. */
		double root_half_extent = 0.0;

		/** @brief Starts a depth-first traversal at the current root. */
		Iterator begin() const
		{
			return Iterator(this, false);
		}

		/** @brief Returns the depth-first traversal end sentinel. */
		Iterator end() const
		{
			return Iterator(this, true);
		}

		/** @brief Allocates an unoccupied node slot and returns its stable index. */
		NodeIndex allocateNode()
		{
			const std::size_t node_index = nodes.emplace();
			if(node_index == danikk_framework::DynamicSparseArray<Node>::invalid_index
				|| node_index >= static_cast<std::size_t>(invalid_node_index))
			{
				if(node_index != danikk_framework::DynamicSparseArray<Node>::invalid_index)
				{
					nodes.erase(node_index);
				}
				return invalid_node_index;
			}
			return static_cast<NodeIndex>(node_index);
		}

		/** @brief Creates a root node if the tree is currently empty. */
		NodeIndex createRoot(const glm::dvec3& center, double half_extent)
		{
			if(root_index != invalid_node_index)
			{
				return root_index;
			}
			root_index = allocateNode();
			if(root_index != invalid_node_index)
			{
				root_center = center;
				root_half_extent = half_extent;
			}
			return root_index;
		}

		/** @brief Creates all eight half-size children of a leaf node. */
		bool splitNode(NodeIndex parent_index)
		{
			if(!nodes.isOccupied(parent_index))
			{
				return false;
			}
			if(nodes[parent_index].hasChildren())
			{
				return true;
			}
			NodeIndex child_indices[8];
			std::uint8_t allocated_child_count = 0;
			for(std::uint8_t index = 0; index < 8; ++index)
			{
				child_indices[index] = allocateNode();
				if(child_indices[index] == invalid_node_index)
				{
					for(std::uint8_t allocated_index = 0; allocated_index < allocated_child_count; ++allocated_index)
					{
						nodes.erase(child_indices[allocated_index]);
					}
					return false;
				}
				allocated_child_count++;
			}
			for(std::uint8_t index = 0; index < 8; ++index)
			{
				nodes[parent_index].child_indices[index] = child_indices[index];
			}
			return true;
		}

		/** @brief Unlinks and frees a leaf node using its parent path from the iterator. */
		bool eraseLeaf(NodeIndex node_index, NodeIndex parent_index, std::uint8_t child_octant_index)
		{
			if(!nodes.isOccupied(node_index) || nodes[node_index].hasChildren())
			{
				return false;
			}
			if(node_index == root_index)
			{
				if(parent_index != invalid_node_index || child_octant_index != 8)
				{
					return false;
				}
				root_index = invalid_node_index;
				return nodes.erase(node_index);
			}
			if(!nodes.isOccupied(parent_index) || child_octant_index >= 8
				|| nodes[parent_index].child_indices[child_octant_index] != node_index)
			{
				return false;
			}
			nodes[parent_index].child_indices[child_octant_index] = invalid_node_index;
			return nodes.erase(node_index);
		}

		/** @brief Wraps the current root in a sparse parent, preserving its octant. */
		NodeIndex wrapRoot(const glm::dvec3& center, double half_extent,
			std::uint8_t old_root_child_index)
		{
			if(old_root_child_index >= 8 || root_index == invalid_node_index)
			{
				return invalid_node_index;
			}
			const NodeIndex old_root_index = root_index;
			const NodeIndex new_root_index = allocateNode();
			if(new_root_index == invalid_node_index)
			{
				return invalid_node_index;
			}
			nodes[new_root_index].child_indices[old_root_child_index] = old_root_index;
			root_index = new_root_index;
			root_center = center;
			root_half_extent = half_extent;
			return new_root_index;
		}

		/** @brief Clears node storage and resets the root while retaining array capacity. */
		void clear()
		{
			nodes.clear();
			root_index = invalid_node_index;
		}
	};
}
