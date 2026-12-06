#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>
#include <danikk_space_engine/vulkan/shader.h>
#include <danikk_framework/dynamic_array.h>
#include <danikk_framework/filesystem.h>
#include <danikk_framework/filestream.h>
#include <cstdlib>

namespace danikk_space_engine
{

	String Shader::readSourceFile(const String& path_string) const
	{
		FileReader reader;
		reader.open(path_string);
		if(!reader.isOpen())
		{
			danikk_space_engine::formatFatalError("Cannot open shader source %", path_string);
		}
		String result(reader.size(), '\0');
		if(reader.read(result.data(), result.size()) != result.size())
		{
			danikk_space_engine::formatFatalError("Cannot read shader source %", path_string);
		}
		return result;
	}

	String Shader::trimPreprocessorLine(const String& line)
	{
		const size_t first = line.find_first_not_of(" \t\r");
		if(first == String::npos)
		{
			return String();
		}
		const size_t last = line.find_last_not_of(" \t\r");
		return line.substr(first, last - first + 1);
	}

	bool Shader::containsPath(const DynamicArray<String>& paths, const String& path)
	{
		for(const String& item : paths)
		{
			if(item == path)
			{
				return true;
			}
		}
		return false;
	}

	bool Shader::hasPragmaOnce(const String& source)
	{
		size_t line_start = 0;
		while(line_start < source.size())
		{
			const size_t line_end = source.find('\n', line_start);
			const String line = source.substr(line_start, line_end == String::npos ? String::npos : line_end - line_start);
			if(trimPreprocessorLine(line) == "#pragma once")
			{
				return true;
			}
			if(line_end == String::npos)
			{
				break;
			}
			line_start = line_end + 1;
		}
		return false;
	}

	void Shader::preprocessShaderFile(const String& source_path, String& output,
		DynamicArray<String>& once_paths, DynamicArray<String>& include_stack) const
	{
		String normalized_string;
		if(!resolvePath(source_path, normalized_string))
		{
			formatFatalError("Cannot resolve shader source path %", source_path);
		}
		const String source = readSourceFile(normalized_string);
		const bool pragma_once = hasPragmaOnce(source);
		if(pragma_once && containsPath(once_paths, normalized_string))
		{
			return;
		}
		if(containsPath(include_stack, normalized_string))
		{
			danikk_space_engine::formatFatalError("Cyclic shader include without #pragma once: %", normalized_string);
		}
		if(pragma_once)
		{
			once_paths.push(normalized_string);
		}
		include_stack.push(normalized_string);

		size_t line_start = 0;
		while(line_start < source.size())
		{
			const size_t line_end = source.find('\n', line_start);
			const size_t line_length = line_end == String::npos ? String::npos : line_end - line_start;
			const String line = source.substr(line_start, line_length);
			const String trimmed = trimPreprocessorLine(line);
			if(trimmed == "#pragma once")
			{
			}
			else if(trimmed.rfind("#include", 0) == 0)
			{
				const size_t quote_start = trimmed.find('"');
				const size_t quote_end = quote_start == String::npos ? String::npos : trimmed.find('"', quote_start + 1);
				if(quote_start == String::npos || quote_end == String::npos)
				{
					danikk_space_engine::formatFatalError("Invalid shader include directive in %", normalized_string);
				}
				const String include_name = trimmed.substr(quote_start + 1, quote_end - quote_start - 1);
				preprocessShaderFile(combinePath(getParentPath(normalized_string), include_name), output, once_paths, include_stack);
			}
			else
			{
				output << line << '\n';
			}
			if(line_end == String::npos)
			{
				break;
			}
			line_start = line_end + 1;
		}
		include_stack.pop();
	}

	String Shader::quoteShellPath(const String& path) const
	{
		const char* path_data = path.c_string();
		String result("'");
		while(*path_data != '\0')
		{
			if(*path_data == '\'')
			{
				result << "'\\''";
			}
			else
			{
				result += *path_data;
			}
			++path_data;
		}
		result += '\'';
		return result;
	}

	Shader::Shader() : device(VK_NULL_HANDLE), module(VK_NULL_HANDLE)
	{
	}

	Shader::~Shader()
	{
		shutdown();
	}

	void Shader::init(const String& path)
	{
		shutdown();
		device = getVulkanContext().getDevice();
		MemoryBuffer compiled_shader_data;
		if(preprocessAndCompileSource(path, compiled_shader_data))
		{
			createModule(path, compiled_shader_data);
			return;
		}

		DataLoader& data_loader = getDataLoader();
		data_loader.getPath() = path;
		if(!data_loader.loadData())
		{
			formatFatalError("Cannot load SPIR-V shader data %", path);
		}
		MemoryBuffer& shader_data = data_loader.getDataBuffer();
		createModule(path, shader_data);
	}

	bool Shader::preprocessAndCompileSource(const String& path, MemoryBuffer& shader_data)
	{
		if(path.rfind("shaders/", 0) != 0 || path.size() < 12 || path.substr(path.size() - 4) != ".spv")
		{
			return false;
		}
		const String executable_directory = getExecutableDirectory();
		const String source_link = combinePath(executable_directory, "shaders_source");
		if(!isSymbolicLink(source_link))
		{
			return false;
		}

		const String source_relative = path.substr(8, path.size() - 8 - 4);
		const String source_path = combinePath(source_link, source_relative);
		if(source_relative.size() < 4)
		{
			formatFatalError("Cannot infer shader stage from source %", source_path);
		}
		const String stage_file = source_relative.substr(source_relative.size() - 4);
		if(stage_file != "vert" && stage_file != "frag" && stage_file != "comp"
			&& stage_file != "geom" && stage_file != "tesc" && stage_file != "tese")
		{
			formatFatalError("Cannot infer shader stage from source %", source_path);
		}
		const String stage = stage_file;

		String preprocessed_source;
		DynamicArray<String> once_paths;
		DynamicArray<String> include_stack;
		preprocessShaderFile(source_path, preprocessed_source, once_paths, include_stack);

		const String temporary_source = combinePath(combinePath(executable_directory, "shader_preprocessed"), source_relative);
		const String output_path = combinePath(combinePath(executable_directory, "data"), path);
		if(!createDirectories(getParentPath(temporary_source)))
		{
			formatFatalError("Cannot create preprocessed shader directory: %", getParentPath(temporary_source));
		}
		if(!createDirectories(getParentPath(output_path)))
		{
			formatFatalError("Cannot create shader output directory: %", getParentPath(output_path));
		}

		FileWriter source_writer;
		source_writer.open(temporary_source);
		if(!source_writer.isOpen() || source_writer.write(preprocessed_source.data(), preprocessed_source.size()) != 1)
		{
			formatFatalError("Cannot write preprocessed shader source %", temporary_source);
		}
		source_writer.close();

		if(std::system("command -v glslc >/dev/null 2>&1") != 0)
		{
			formatFatalError("Shader source link is active, but glslc was not found in PATH");
		}
		String command("glslc -fshader-stage=");
		command << stage << ' ' << quoteShellPath(temporary_source) << " -o " << quoteShellPath(output_path);
		if(std::system(command.c_string()) != 0)
		{
			formatFatalError("glslc failed to compile shader source %", source_path);
		}
		removeFile(temporary_source);

		FileReader output_reader;
		output_reader.open(output_path);
		if(!output_reader.isOpen())
		{
			formatFatalError("glslc did not create shader output %", output_path);
		}
		shader_data.resize(output_reader.size());
		if(output_reader.read(shader_data.data(), shader_data.size()) != shader_data.size())
		{
			formatFatalError("Cannot read compiled shader output %", output_path);
		}
		return true;
	}

	void Shader::createModule(const String& path, MemoryBuffer& shader_data)
	{
		if(shader_data.size() < sizeof(uint32) * 5 || shader_data.size() % sizeof(uint32) != 0)
		{
			formatFatalError("Invalid SPIR-V shader data size for %", path);
		}
		const uint32* code = reinterpret_cast<const uint32*>(shader_data.data());
		if(code[0] != 0x07230203)
		{
			formatFatalError("Invalid SPIR-V magic number in %", path);
		}

		VkShaderModuleCreateInfo create_info{};
		create_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
		create_info.codeSize = shader_data.size();
		create_info.pCode = code;
		const VkResult result = vkCreateShaderModule(device, &create_info, nullptr, &module);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create shader module for %: VkResult %", path, static_cast<int32>(result));
		}
	}

	void Shader::shutdown()
	{
		if(module != VK_NULL_HANDLE && device != VK_NULL_HANDLE)
		{
			vkDestroyShaderModule(device, module, nullptr);
		}
		module = VK_NULL_HANDLE;
		device = VK_NULL_HANDLE;
	}

	VkShaderModule Shader::getModule() const
	{
		return module;
	}
}
