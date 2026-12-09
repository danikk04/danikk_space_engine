#include <algorithm>
#include <cstring>

#include <danikk_space_engine/core/profiler.h>

namespace danikk_space_engine
{
	using namespace danikk_framework;

	ProfilerRegistry& getProfilerRegistry()
	{
		static ProfilerRegistry registry;
		return registry;
	}

	void ProfilerRegistry::registerProfiler(Profiler* profiler)
	{
		std::lock_guard lock(mutex);
		profilers.push(profiler);
	}

	void ProfilerRegistry::unregisterProfiler(Profiler* profiler)
	{
		std::lock_guard lock(mutex);
		for(size_t index = 0; index < profilers.size(); ++index)
		{
			if(profilers[index] != profiler)
			{
				continue;
			}
			for(size_t move_index = index + 1; move_index < profilers.size(); ++move_index)
			{
				profilers[move_index - 1] = profilers[move_index];
			}
			profilers.resize(profilers.size() - 1);
			return;
		}
	}

	void ProfilerRegistry::copySnapshots(DynamicArray<ThreadProfilerSnapshot>& snapshots)
	{
		std::lock_guard lock(mutex);
		size_t snapshot_count = 0;
		for(size_t index = 0; index < profilers.size(); ++index)
		{
			if(snapshot_count >= snapshots.size())
			{
				snapshots.pushCtor();
			}
			if(profilers[index]->copySnapshot(snapshots[snapshot_count]))
			{
				++snapshot_count;
			}
		}
		snapshots.resize(snapshot_count);
	}

	Profiler::Profiler() : nodes(16), scope_stack(16), scope_cache(16)
	{
		getProfilerRegistry().registerProfiler(this);
	}

	Profiler::~Profiler()
	{
		getProfilerRegistry().unregisterProfiler(this);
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

	void Profiler::setCycleName(const char* name)
	{
		cycle_name = name == nullptr ? "THREAD" : name;
	}

	void Profiler::beginCycle()
	{
		if(report_cycle_count == 0)
		{
			report_start_time = std::chrono::steady_clock::now();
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
		++report_cycle_count;
		for(Node& node : nodes)
		{
			node.total_nanoseconds += node.cycle_nanoseconds;
			node.total_calls += node.cycle_calls;
			node.cycle_nanoseconds = 0;
			node.cycle_calls = 0;
		}
		const auto report_time = now - report_start_time;
		if(report_time < report_interval)
		{
			return;
		}
		publishSnapshot(std::chrono::duration<double, std::milli>(report_time).count());
		for(Node& node : nodes)
		{
			node.total_nanoseconds = 0;
			node.total_calls = 0;
		}
		report_cycle_count = 0;
		report_start_time = now;
	}

	void Profiler::publishSnapshot(double elapsed_milliseconds)
	{
		DynamicArray<uint8> has_children(nodes.size(), 0);
		for(const Node& node : nodes)
		{
			if(node.parent_id < nodes.size())
			{
				has_children[node.parent_id] = 1;
			}
		}
		DynamicArray<ProfilerFunctionSnapshot> functions;
		double total_leaf_milliseconds = 0.0;
		for(size_t index = 0; index < nodes.size(); ++index)
		{
			const Node& node = nodes[index];
			if(has_children[index] || node.total_calls == 0)
			{
				continue;
			}
			ProfilerFunctionSnapshot& function = functions.pushCtor();
			function.name = node.name;
			function.average_milliseconds = static_cast<double>(node.total_nanoseconds)
				/ static_cast<double>(report_cycle_count) / 1000000.0;
			total_leaf_milliseconds += function.average_milliseconds;
		}
		for(size_t index = 1; index < functions.size(); ++index)
		{
			ProfilerFunctionSnapshot value = functions[index];
			size_t insertion_index = index;
			while(insertion_index > 0
				&& functions[insertion_index - 1].average_milliseconds < value.average_milliseconds)
			{
				functions[insertion_index] = functions[insertion_index - 1];
				--insertion_index;
			}
			functions[insertion_index] = value;
		}
		const double average_cycle_milliseconds = elapsed_milliseconds / static_cast<double>(report_cycle_count);
		double unprofiled_milliseconds = average_cycle_milliseconds - total_leaf_milliseconds;
		if(unprofiled_milliseconds < 0.0)
		{
			unprofiled_milliseconds = 0.0;
		}
		for(ProfilerFunctionSnapshot& function : functions)
		{
			function.load_fraction = average_cycle_milliseconds > 0.0
				? static_cast<float>(function.average_milliseconds / average_cycle_milliseconds) : 0.0f;
		}
		std::lock_guard lock(snapshot_mutex);
		published_thread_name = cycle_name;
		published_cycle_milliseconds = average_cycle_milliseconds;
		published_unprofiled_milliseconds = unprofiled_milliseconds;
		published_functions = std::move(functions);
		has_published_snapshot = true;
	}

	bool Profiler::copySnapshot(ThreadProfilerSnapshot& snapshot) const
	{
		std::lock_guard lock(snapshot_mutex);
		if(!has_published_snapshot)
		{
			return false;
		}
		snapshot.thread_name = published_thread_name;
		snapshot.average_cycle_milliseconds = published_cycle_milliseconds;
		snapshot.unprofiled_milliseconds = published_unprofiled_milliseconds;
		snapshot.functions = published_functions;
		return true;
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
