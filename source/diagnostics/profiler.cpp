#include <algorithm>
#include <cstring>

#include <danikk_framework/dynamic_array.h>
#include <danikk_framework/log.h>

#include <danikk_space_engine/diagnostics/profiler.h>

namespace danikk_space_engine
{
	using namespace danikk_framework;

	namespace
	{
		using Clock = std::chrono::steady_clock;
		constexpr uint32 invalid_node_id = static_cast<uint32>(-1);
		constexpr size_t no_node = static_cast<size_t>(-1);
		constexpr auto report_interval = std::chrono::seconds(1);
		constexpr auto slow_frame_time = std::chrono::milliseconds(30);

		struct Node
		{
			const char* name = nullptr;
			uint32 parent_id = invalid_node_id;
			uint64 frame_nanoseconds = 0;
			uint64 frame_calls = 0;
			uint64 total_nanoseconds = 0;
			uint64 maximum_frame_nanoseconds = 0;
			uint64 total_calls = 0;
		};

		struct ScopeCacheEntry
		{
			const char* name = nullptr;
			uint32 parent_id = invalid_node_id;
			uint32 node_id = invalid_node_id;
		};

		// The engine opens frames on the render thread. Watchers on other threads remain inactive.
		thread_local bool frame_active = false;
		Clock::time_point frame_start_time;
		Clock::time_point report_start_time;
		uint64 report_frame_count = 0;
		bool report_has_slow_frame = false;
		double minimum_scope_time_ms = 1.0;

		template<typename T>
		DynamicArray<T>& scopeStorage()
		{
			// The initial allocation makes the framework memory tracker outlive this array.
			static DynamicArray<T> storage(16);
			return storage;
		}

		uint32 beginScope(const char* name)
		{
			auto& nodes = scopeStorage<Node>();
			auto& scope_stack = scopeStorage<uint32>();
			auto& scope_cache = scopeStorage<ScopeCacheEntry>();
			const uint32 parent_id = scope_stack.empty() ? invalid_node_id : scope_stack.peek();
			for(const ScopeCacheEntry& cached : scope_cache)
			{
				if(cached.name == name && cached.parent_id == parent_id)
				{
					scope_stack.push(cached.node_id);
					return cached.node_id;
				}
			}

			uint32 node_id = invalid_node_id;
			for(uint32 index = 0; index < nodes.size(); ++index)
			{
				const Node& node = nodes[index];
				if(node.parent_id == parent_id && std::strcmp(node.name, name) == 0)
				{
					node_id = index;
					break;
				}
			}
			if(node_id == invalid_node_id)
			{
				node_id = static_cast<uint32>(nodes.size());
				nodes.push(Node{name, parent_id});
			}
			scope_cache.push(ScopeCacheEntry{name, parent_id, node_id});
			scope_stack.push(node_id);
			return node_id;
		}

		void logReportChildren(const DynamicArray<size_t>& first_child, const DynamicArray<size_t>& next_sibling, size_t parent, size_t depth)
		{
			const auto& nodes = scopeStorage<Node>();
			constexpr char indentation[] = "                                ";
			constexpr size_t max_indent = sizeof(indentation) - 1;
			for(size_t index = first_child[parent]; index != no_node; index = next_sibling[index])
			{
				const Node& node = nodes[index];
				const double average_ms = static_cast<double>(node.total_nanoseconds) / report_frame_count / 1000000.0;
				const double peak_ms = static_cast<double>(node.maximum_frame_nanoseconds) / 1000000.0;
				const bool visible = node.total_calls > 0 && std::max(average_ms, peak_ms) >= minimum_scope_time_ms;
				if(visible)
				{
					const size_t spaces = std::min(depth * 2, max_indent);
					formatLogInfo("% %: avg % ms/tick, max % ms/tick, calls %",
						indentation + max_indent - spaces, node.name, average_ms, peak_ms, node.total_calls);
				}
				logReportChildren(first_child, next_sibling, index, depth + (visible ? 1 : 0));
			}
		}

		void logReport(double elapsed_ms)
		{
			formatLogInfo("CPU profile: % ticks in % ms", report_frame_count, elapsed_ms);
			const auto& nodes = scopeStorage<Node>();
			const size_t root = nodes.size();
			DynamicArray<size_t> first_child(root + 1, no_node);
			DynamicArray<size_t> next_sibling(root, no_node);
			for(size_t index = root; index > 0;)
			{
				--index;
				const size_t parent = std::min(static_cast<size_t>(nodes[index].parent_id), root);
				next_sibling[index] = first_child[parent];
				first_child[parent] = index;
			}
			logReportChildren(first_child, next_sibling, root, 0);
		}
	}

	Watcher::Watcher(const char* name)
		: node_id(frame_active ? beginScope(name == nullptr ? "(unnamed)" : name) : invalid_node_id),
		  start_time(node_id == invalid_node_id ? Clock::time_point{} : Clock::now())
	{
	}

	Watcher::~Watcher()
	{
		if(!frame_active || node_id == invalid_node_id)
		{
			return;
		}
		const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start_time);
		auto& scope_stack = scopeStorage<uint32>();
		if(!scope_stack.empty() && scope_stack.peek() == node_id)
		{
			scope_stack.pop();
		}
		Node& node = scopeStorage<Node>()[node_id];
		node.frame_nanoseconds += static_cast<uint64>(elapsed.count());
		++node.frame_calls;
	}

	void profiler::setMinimumScopeTimeMilliseconds(double milliseconds)
	{
		minimum_scope_time_ms = std::max(0.0, milliseconds);
	}

	void profiler::beginFrame()
	{
		frame_start_time = Clock::now();
		if(report_frame_count == 0)
		{
			report_start_time = frame_start_time;
		}
		frame_active = true;
	}

	void profiler::endFrame()
	{
		if(!frame_active)
		{
			return;
		}
		const auto now = Clock::now();
		frame_active = false;
		report_has_slow_frame |= now - frame_start_time > slow_frame_time;
		++report_frame_count;
		auto& nodes = scopeStorage<Node>();
		for(Node& node : nodes)
		{
			node.total_nanoseconds += node.frame_nanoseconds;
			node.total_calls += node.frame_calls;
			node.maximum_frame_nanoseconds = std::max(node.maximum_frame_nanoseconds, node.frame_nanoseconds);
			node.frame_nanoseconds = 0;
			node.frame_calls = 0;
		}
		const auto report_time = now - report_start_time;
		if(report_time < report_interval)
		{
			return;
		}
		const double elapsed_ms = std::chrono::duration<double, std::milli>(report_time).count();
		if(report_has_slow_frame || static_cast<double>(report_frame_count) * 1000.0 < elapsed_ms * 40.0)
		{
			logReport(elapsed_ms);
		}
		for(Node& node : nodes)
		{
			node.total_nanoseconds = 0;
			node.maximum_frame_nanoseconds = 0;
			node.total_calls = 0;
		}
		report_frame_count = 0;
		report_has_slow_frame = false;
	}
}
