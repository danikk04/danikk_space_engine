#include <algorithm>
#include <cstring>

#include <danikk_framework/log.h>

#include <danikk_space_engine/core/profiler.h>

namespace danikk_space_engine
{
	using namespace danikk_framework;

	namespace
	{
		constexpr auto report_interval = std::chrono::seconds(1);
		constexpr auto slow_cycle_time = std::chrono::milliseconds(30);
	}

	Profiler::Profiler()
		: nodes(16), scope_stack(16), scope_cache(16)
	{
	}

	Profiler& getThreadProfiler()
	{
		static thread_local Profiler profiler;
		return profiler;
	}

	uint32 Profiler::beginScope(const char* name)
	{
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

	void Profiler::endScope(uint32 node_id, uint64 elapsed_nanoseconds)
	{
		if(!scope_stack.empty() && scope_stack.peek() == node_id)
		{
			scope_stack.pop();
		}
		Node& node = nodes[node_id];
		node.cycle_nanoseconds += elapsed_nanoseconds;
		++node.cycle_calls;
	}

	void Profiler::logReportChildren(const DynamicArray<size_t>& first_child,
		const DynamicArray<size_t>& next_sibling, size_t parent, size_t depth) const
	{
		constexpr char indentation[] = "                                ";
		constexpr size_t max_indent = sizeof(indentation) - 1;
		for(size_t index = first_child[parent]; index != no_node; index = next_sibling[index])
		{
			const Node& node = nodes[index];
			const double average_ms = static_cast<double>(node.total_nanoseconds) / report_cycle_count / 1000000.0;
			const double peak_ms = static_cast<double>(node.maximum_cycle_nanoseconds) / 1000000.0;
			const bool visible = node.total_calls > 0 && std::max(average_ms, peak_ms) >= minimum_scope_time_ms;
			if(visible)
			{
				const size_t spaces = std::min(depth * 2, max_indent);
				formatLogInfo("% %: avg % ms/%, max % ms/%, calls %",
					indentation + max_indent - spaces, node.name, average_ms, cycle_name, peak_ms, cycle_name, node.total_calls);
			}
			logReportChildren(first_child, next_sibling, index, depth + (visible ? 1 : 0));
		}
	}

	void Profiler::logReport(double elapsed_ms) const
	{
		formatLogInfo("CPU % profile: % cycles in % ms", cycle_name, report_cycle_count, elapsed_ms);
		bool has_visible_scope = false;
		for(const Node& node : nodes)
		{
			const double average_ms = static_cast<double>(node.total_nanoseconds) / report_cycle_count / 1000000.0;
			const double peak_ms = static_cast<double>(node.maximum_cycle_nanoseconds) / 1000000.0;
			if(node.total_calls > 0 && std::max(average_ms, peak_ms) >= minimum_scope_time_ms)
			{
				has_visible_scope = true;
				break;
			}
		}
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
		if(!has_visible_scope)
		{
			formatLogInfo("No scope met the % ms threshold; top-level timings:", minimum_scope_time_ms);
			for(const Node& node : nodes)
			{
				if(node.parent_id != invalid_node_id || node.total_calls == 0)
				{
					continue;
				}
				const double average_ms = static_cast<double>(node.total_nanoseconds) / report_cycle_count / 1000000.0;
				const double peak_ms = static_cast<double>(node.maximum_cycle_nanoseconds) / 1000000.0;
				formatLogInfo("%: avg % ms/%, max % ms/%, calls %", node.name, average_ms, cycle_name,
					peak_ms, cycle_name, node.total_calls);
			}
		}
	}

	void Profiler::setMinimumScopeTimeMilliseconds(double milliseconds)
	{
		minimum_scope_time_ms = std::max(0.0, milliseconds);
	}

	void Profiler::setCycleName(const char* name)
	{
		cycle_name = name == nullptr ? "cycle" : name;
	}

	void Profiler::beginCycle()
	{
		cycle_start_time = std::chrono::steady_clock::now();
		if(report_cycle_count == 0)
		{
			report_start_time = cycle_start_time;
		}
		cycle_active = true;
	}

	void Profiler::endCycle()
	{
		if(!cycle_active)
		{
			return;
		}
		const auto now = std::chrono::steady_clock::now();
		cycle_active = false;
		report_has_slow_cycle |= now - cycle_start_time > slow_cycle_time;
		++report_cycle_count;
		for(Node& node : nodes)
		{
			node.total_nanoseconds += node.cycle_nanoseconds;
			node.total_calls += node.cycle_calls;
			node.maximum_cycle_nanoseconds = std::max(node.maximum_cycle_nanoseconds, node.cycle_nanoseconds);
			node.cycle_nanoseconds = 0;
			node.cycle_calls = 0;
		}
		const auto report_time = now - report_start_time;
		if(report_time < report_interval)
		{
			return;
		}
		const double elapsed_ms = std::chrono::duration<double, std::milli>(report_time).count();
		if(report_has_slow_cycle || static_cast<double>(report_cycle_count) * 1000.0 < elapsed_ms * 40.0)
		{
			logReport(elapsed_ms);
		}
		for(Node& node : nodes)
		{
			node.total_nanoseconds = 0;
			node.maximum_cycle_nanoseconds = 0;
			node.total_calls = 0;
		}
		report_cycle_count = 0;
		report_has_slow_cycle = false;
	}

	Watcher::Watcher(const char* name)
		: profiler(&getThreadProfiler()),
		  node_id(profiler->cycle_active ? profiler->beginScope(name == nullptr ? "(unnamed)" : name) : Profiler::invalid_node_id),
		  start_time(node_id == Profiler::invalid_node_id ? std::chrono::steady_clock::time_point{} : std::chrono::steady_clock::now())
	{
	}

	Watcher::~Watcher()
	{
		if(node_id == Profiler::invalid_node_id || !profiler->cycle_active)
		{
			return;
		}
		const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start_time);
		profiler->endScope(node_id, static_cast<uint64>(elapsed.count()));
	}
}
