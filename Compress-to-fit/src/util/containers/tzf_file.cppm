/*
*   Copyright (C) 2026 Roan Bukaci
*   SPDX-License-Identifier: GPL-3.0
*
*   Implements 'File' which represents an ordinary or encoded file
*/

module;
#include <mio/mmap.hpp>
#include <cassert>
#include <utility>
#include "../../common/sink.hpp"
#if defined(__INTELLISENSE__)
#include "../../for_intellisense/everything.hpp"
#endif

export module containers.file;

import parser;
import std.compat;
import util;
namespace fs = std::filesystem;



constexpr std::string_view SIGNATURE = "CTF-1";
									//SIGNATURE     +   IDENTIFIER    	
export constexpr size_t FILE_HEADER_SIZE = SIGNATURE.size() + sizeof(size_t) + sizeof(uint16_t) + sizeof(uint8_t) + sizeof(uint8_t);
enum class HEADER_OFFSET
{
	SIGNATURE = 0,
	ID = ::SIGNATURE.size(),
	COUNT = ID + sizeof(uint16_t),
	COMP_TYPE = COUNT + sizeof(size_t),
	COMP_PRESET = COMP_TYPE + sizeof(uint8_t),
	MAX = COMP_PRESET + sizeof(uint8_t),
};

///									TZF		FILE	HEADER
///	 ___________________________________________________________________________________________________________________
/// | 		     |									 |								|				 |				    |
/// |  SIGNATURE | Identifier (file splitting) (u64) |  Count(file splitting)(u16)  |  CompType(u8)  |  CompPreset(u8)  |
/// |____________|___________________________________|______________________________|________________|__________________|
///				 ↑								     ↑								↑                ↑				    ↑
///	HEADER_OFFSET::ID			  HEADER_OFFSET::COUNT			   /*...*/::COMP_TYPE	HEADER_OFFSET::COMP_PRESET		HEADER_OFFSET::MAX
		 
//avoid padding in files
#pragma pack(push, 1)
struct Header
{
	size_t identifier;
	uint16_t count;
	CompType comp_type;
	CompPreset preset;
};
#pragma pack(pop)

export struct FileOptions
{
	fs::path path;
	std::optional<Header> header;
	bool delete_on_dtor = false;

	[[nodiscard]] auto already_compressed() const noexcept
	{
		return fs::exists(path) and header.has_value();
	}
};

void try_throw_IO_error(std::ios_base::iostate const state, fs::path const& path) noexcept(false)
{
	if (((state & std::ios_base::failbit) != 0) and (state & std::ios_base::eofbit) == 0)
		report({ErrorType::FILE_CORRUPTED, path.string(), {}});

	if ((state & std::ios_base::badbit) != 0)//we fucked fucked
		report({ErrorType::DRIVE_ERROR, path.string(), {}});
}

/**
 * @brief Interpret a file as to retrieve custom information
 * @details An interpreted file is one where we have the knowledge about it to fill #FileOptions
 */
export class File
{
public:

	/**
	 * @brief Construct member types, such as #FileOptions. This ctor should be used when a file is to be compressed
	 * @param options Options to create and customize to the file
	 */
	explicit File(parser::Options options)
		:options_(std::move(options))
	{
		if (options_.concatenate_files)
		{
			concatenate_files(options_.filename_in);
		}

		auto const extracted_header = extract_info(options_.filename_in);

		in_file_options = FileOptions{ .path = options_.filename_in, .header = extracted_header};

		//TODO: What if the uncompressed file is a compressed file?
		if (!extracted_header or options_.force_compression)
		{
			out_file = create_file(options_.filename_out);//create the file with header
		}
		else
		{
			options_.filename_out.replace_extension("");
			out_file.open(options_.filename_out, std::ios::binary);//create empty file
		}
	}

	/**
	 * @brief Write to the output file.
	 */
	template <typename T>
	File& write(std::span<T> buffer) noexcept(false)
	{
		out_file.write(reinterpret_cast<const char*>(buffer.data()), buffer.size() * sizeof(T));
		try_throw_IO_error(out_file.rdstate(), options_.filename_out);
		return *this;
	}

	/**
	 * @brief Write to file (forwarding the actual write function) with IO error protection
	 * @param bytes Bytes to write to file
	 * @param num Number of bytes
	 *
	 * @throws std::runtime_exception An ErrorType
	 */
	File& write(const char* bytes, std::streamsize const num)
	{
		out_file.write(bytes, num);
		try_throw_IO_error(out_file.rdstate(), options_.filename_out);
		return *this;
	}

	/**
	 * @brief Split an encoded file into a certain number of encoded (with header) files 
	 * @param path to be split
	 * @param portions number of files that will be made
	 */
	static void split_file(fs::path const& path, size_t portions)
	{

		if (portions == 1) return;

		if ((portions < 1 or portions > N_FILES_LIMIT) or (fs::file_size(path) / portions) < SIZE_FILES_MIN)
			report({.message_ID_or_progress=WarningType::PORTIONS_OUT_OF_RANGE, .failure=std::to_string(portions), .compressing={}});


		std::ifstream source_file{ path, std::ios::binary };
		assert(has_signature(source_file));

		if (!fs::exists(path)) report({ErrorType::PATH_NOT_FOUND, path.string(), {}});
		auto Header = extract_info(path);

		//move to the ID section
		source_file.seekg(static_cast<size_t>(HEADER_OFFSET::ID));
		auto portions_size = fs::file_size(path) / portions;

		std::vector<char> buffer(portions_size);

		auto out_path = path.parent_path() / "output";
		fs::create_directory(out_path);


		//Set up a random number such that num < size_t::max
		std::random_device seed;
		std::default_random_engine rng(seed());
		std::uniform_int_distribution<size_t> dist(1, std::numeric_limits<uint16_t>::max());
		auto id = dist(rng);

		for (uint16_t file_n = 0; file_n < portions; file_n++)
		{
			//create a file with same comp_type and preset, but with id as ID. This file ends with _<file_n>
			auto file = create_file(Header.value().comp_type, Header.value().preset, out_path / (path.stem().string() + '_' + std::to_string(file_n) + FILE_EXTENSION), id, file_n);

			//We are at the last file, may be smaller than portions_size and/or SIZE_FILES_MIN
			if (portions_size > (fs::file_size(path) - source_file.tellg()))
				buffer.resize(fs::file_size(path) - source_file.tellg());

			source_file.read(buffer.data(), buffer.size());
			file.write(buffer.data(), buffer.size());
		}

		try
		{
			switch (errno)
			{
			case ENOSPC:
			case EIO:
			case ENFILE:
			case EMFILE:
				report({ErrorType::DRIVE_ERROR, path.string(), {}});
			default:
				break;
			}
		}
		catch (std::runtime_error const&)
		{
			fs::remove_all(out_path);
			std::terminate();//terminate as to not call fs::remove(path), also, if these errors do happen it is a good idea to drop everything
		}
		source_file.close();

		fs::remove(path);
	}

	/**
	* @brief Read a file into a vector. Will call throw_error if file is not found or inaccessible.
	* @param in_path Location of file.
	* @param received_data The vector that will be filled.
	* @param pos Read position.
	* @param num Number of Sym(s) to read
	*/
	template <typename T, typename Alloc = std::allocator<T>>
	static void read_file(const fs::path& in_path, std::vector<T, Alloc>& received_data, size_t const pos = 0, std::streamsize const num = std::numeric_limits<std::streamsize>::max())
	{
		if (!fs::exists(in_path))
		{
			report({ErrorType::PATH_NOT_FOUND, in_path.string(), {}});
		}

		std::ifstream in_file{ in_path, std::ios::ate | std::ios::binary };

		if (!in_file.is_open())
		{
			report({ErrorType::PATH_NOT_ACCESSIBLE, in_path.string(), {}});
		}

		auto const size_to_read = [num, in_path]
		{
			if (num == std::numeric_limits<std::streamsize>::max())
			{
				return fs::file_size(in_path) * sizeof(T);
			}
			return num * sizeof(T);
		}();

		received_data.resize(size_to_read);

		in_file.seekg(pos);
		in_file.read(reinterpret_cast<char*>(received_data.data()), size_to_read);

		try_throw_IO_error(in_file.rdstate(), in_path);
	}

	/**
	* @brief Read a file into a vector. Will call throw_error if file is not found or inaccessible.
	* @param received_data The vector that will be filled.
	* @param pos Read position.
	* @param num Number of Sym(s) to read
	*/
	template <typename T, typename Alloc = std::allocator<T>>
	auto read(std::vector<T, Alloc>& received_data, size_t const pos = 0, std::streamsize const num = std::numeric_limits<std::streamsize>::max()) const -> void
	{
		read_file(in_file_options.path, received_data, pos, num);
	}

	/**
	 * @brief Check if file has the #SIGNATURE in the header. Non-throwing version of #check_signature.
	 * @return True if file has signature, false if not.
	 *
	 * @param file File to be checked.
	 * @pre The file shall already exist and be accessible.
	 * @post file will be unchanged.
	 */
	static bool has_signature(std::fstream& file)
	{
		auto save_pos = file.tellg();
		file.seekg(0);
		std::string buffer(SIGNATURE.size(), ' ');
		file.read(buffer.data(), buffer.size());
		file.seekg(save_pos);

		return buffer == SIGNATURE.data();
	}
	
	/**
	 * @brief Check if file has the #SIGNATURE in the header. Non-throwing version of #check_signature.
	 * @return True if file has signature, false if not.
	 *
	 * @param file File to be checked.
	 * @pre The file shall already exist and be accessible.
	 * @post file will be unchanged.
	 */
	static bool has_signature(std::ifstream& file)
	{
		auto save_pos = file.tellg();
		file.seekg(0);
		std::string buffer(SIGNATURE.size(), ' ');
		file.read(buffer.data(), buffer.size());
		file.seekg(save_pos);

		return buffer == SIGNATURE.data();
	}

	/**
	 * @brief Extract information from the header of the tzf file.
	 * @param path
	 * @return A FileOptions type constructed with the obtained information
	 *
	 * @pre path shall exist and be accessible.
	 */
	static auto extract_info(fs::path const& path) -> std::optional<Header>
	{
		std::ifstream file{ path, std::ios::binary };

		return extract_info(file, path);
	}

	/**
	 * @brief Extract information from the header of the tzf file.
	 * @param path Will not be used to construct a stream
	 * @param file The file the information will be extracted from
	 * @return A FileOptions type constructed with the obtained information
	 *
	 * @pre path shall exist and be accessible.
	 */
	static auto extract_info(std::ifstream& file, fs::path const& path) -> std::optional<Header>
	{

		//we are dealing with an already compressed file
		if (has_signature(file))
		{
			file.seekg(static_cast<size_t>(HEADER_OFFSET::ID));

			std::byte buffer[sizeof(Header)] = { std::byte{0} };
			file.read(reinterpret_cast<char*>(buffer), sizeof(Header));

			auto header = std::bit_cast<Header>(buffer);

			if (header.comp_type >= CompType::MAX or header.preset > COMP_MAX)
				report({ErrorType::FILE_CORRUPTED, path.string(), {}});

			try_throw_IO_error(file.rdstate(), path);

			return std::optional{header};
		}

		return std::optional<Header>{};
	}

	static auto create_file(CompType const comp_type, CompPreset const comp_preset, fs::path const& path, size_t id, uint16_t count) -> std::ofstream
	{
		std::ofstream file(path, std::ios::binary | std::ios::trunc);

		file.seekp(0);
		file.write(SIGNATURE.data(), SIGNATURE.size());
		file.write(reinterpret_cast<char const*>(&id), sizeof(decltype(id)));
		file.write(reinterpret_cast<char const*>(&count), sizeof(decltype(count)));
		file.seekp(static_cast<int>(HEADER_OFFSET::COMP_PRESET));
		auto temp = static_cast<uint8_t>(comp_type);
		file.write(reinterpret_cast<char const*>(&temp), sizeof(decltype(temp)));
		temp = static_cast<uint8_t>(comp_preset);
		file.write(reinterpret_cast<char const*>(&temp), sizeof(decltype(temp)));

		return file;
	}

	[[nodiscard]] auto get_in_file_options() const noexcept -> FileOptions const& { return in_file_options; }
	[[nodiscard]] auto get_ref_out_stream() noexcept -> std::ofstream& { return out_file; }
	[[nodiscard]] auto size_in_file() const noexcept { return fs::file_size(in_file_options.path); }
	[[nodiscard]] auto size_out_file() const noexcept { return fs::file_size(options_.filename_out); }
	[[nodiscard]] auto payload_size() const noexcept { return size_in_file() - FILE_HEADER_SIZE; }
	[[nodiscard]] auto empty_payload() const noexcept { return payload_size() == 0; }
private:
	FileOptions in_file_options;
	parser::Options options_;
	std::ofstream out_file;

	/**
	* @brief Check if #file_options.path has the #SIGNATURE in the header, throws if not.
	*/
	void check_signature()
	{
		std::ifstream file{ in_file_options.path, std::ios::binary };

		file.seekg(0);
		std::string buffer(SIGNATURE.size(), ' ');
		file.read(buffer.data(), buffer.size());
		if (buffer != SIGNATURE.data())//not recognized
		{
			report({ErrorType::FILE_INVALID, in_file_options.path, {}});
		}
	}
	
	/**
	 * @brief Check if #file_options.path has the #SIGNATURE in the header. Non-throwing version of #check_signature.
	 * @return True if #file_options.path has signature, false if not.
	 * 
	 * @pre The file shall already exist and be accessible.
	 */
	auto has_signature() const -> bool
	{
		std::ifstream file{ in_file_options.path, std::ios::binary };

		file.seekg(0);
		std::string buffer(SIGNATURE.size(), ' ');
		file.read(buffer.data(), buffer.size());
		if (buffer != SIGNATURE.data())//not recognized
		{
			return false;
		}
		return true;
	}


	/**
	 * @brief Creates a compressed file(header) with the details of #cli_options. If file exists, it is not cleared.
	 * @param path Where the file is created
	 * @return A stream to the file.
	 */
	[[maybe_unused]] auto create_file(fs::path const& path) const -> std::ofstream
	{
		return create_file(path, {0, 0, static_cast<CompType>(options_.compressor),static_cast<CompPreset>(options_.preset)});
	}

	/**
	 * @brief Creates a compressed file(header). If file exists, it is cleared.
	 * @param path Where the file is created
	 * @return A stream to the file.
	 */
	[[maybe_unused]] static auto create_file(fs::path const& path, Header options) -> std::ofstream
	{
		fs::remove(path);
		std::ofstream file{ path, std::ios::binary | std::ios::trunc };

		file.seekp(static_cast<size_t>(HEADER_OFFSET::SIGNATURE));
		file.write(SIGNATURE.data(), SIGNATURE.size());
		file.seekp(static_cast<size_t>(HEADER_OFFSET::ID));

		constexpr size_t id_temp = 0;
		file.write(reinterpret_cast<char const*>(&id_temp), sizeof(size_t));

		auto temp_u16 = options.count;
		file.write(reinterpret_cast<char const*>(&temp_u16), sizeof(decltype(temp_u16)));

		auto temp = static_cast<uint8_t>(options.comp_type);
		file.write(reinterpret_cast<char const*>(&temp), sizeof(decltype(temp)));

		temp = static_cast<uint8_t>(options.preset);
		file.write(reinterpret_cast<char const*>(&temp), sizeof(decltype(temp)));

		return file;
	}

	/**
	 * @brief Concatenate files found in #path into a new file, if 
	 * @param path 
	 * @return path to the new concatenated file
	 * @todo What even is this bs?
	 */
	auto concatenate_files(fs::path const& path) -> fs::path
	{
		std::vector<std::pair<fs::path, uint16_t>> files_to_concat{};//uint16_t is here to keep a temporary copy of count (we sacrifice a bit of memory for fewer drive accesses)
		std::vector<size_t> ignored_ids{};

		size_t id{};
		bool id_not_set_yet = true;

		//add the files to concatenate to #files_to_concat
		for (auto const& dir_entry : fs::directory_iterator{ path })
		{
			if (!dir_entry.is_regular_file())
				continue;

			auto info = extract_info(dir_entry);

			if (!info.has_value())//basically if it's not a tzf file
				continue;

			//do this at first, if it is not the first time it's because the user refused both possible ids. Check the following code.
			if (id_not_set_yet and std::ranges::find(ignored_ids, info.value().identifier) == ignored_ids.end())
			{
				id = info.value().identifier;
				id_not_set_yet = false;
				files_to_concat.push_back({ dir_entry, info.value().count });
				continue;//skip the rest!!!
			}
			
			//if id is different from identifier and identifier was not ignored
			if (id != info.value().identifier and std::ranges::find(ignored_ids, info.value().identifier) == ignored_ids.end())
			{
				auto const warn = files_to_concat.back().first.filename().string() + " " + dir_entry.path().filename().string();
				report({.message_ID_or_progress = WarningType::CONCAT_AMBIGUITY, .failure = warn, .compressing = {}});
				assert(false && "Adapt this code for a possible gui build");
				std::println("Choose which of these files are part of the concatenation. Insert '1' or '2' for the respective file. If neither of these is, insert '0', we will find the next possible file.");
				auto choice = 0;
				//get user to resolve the ambiguity
				while (true)
				{
					std::cin >> choice;

					//1 is minimum_entry and 2 is dir_entry and 3 is neither
					if (choice == 1)
					{
						ignored_ids.push_back(id);
						id_not_set_yet = true;
						std::println("You selected {}", files_to_concat.back().first.filename().string());
						files_to_concat.clear();
					}
					else if (choice == 2)
					{
						ignored_ids.push_back(info.value().identifier);
						id_not_set_yet = true;
						std::println("You selected {}", dir_entry.path().filename().string());
						files_to_concat.clear();
					}
					else if (choice == 0)
					{
						ignored_ids.push_back(id);
						ignored_ids.push_back(info.value().identifier);
						id_not_set_yet = true;
						files_to_concat.clear();
					}
					else
						std::println("Get it right you stoopid. Insert '1', '2', or '0' if neither file is correct.");
				}
			}
			else//everything goes as expected
			{
				files_to_concat.push_back({ dir_entry, info.value().count });
			}

		}

		auto example = extract_info(files_to_concat[0].first);
		example.value().count = 0;
		std::ofstream file{ create_file(options_.filename_out, example.value()) };

		//sort the files base on their count
		std::ranges::sort(files_to_concat,
		                  [](std::pair<fs::path, uint16_t> const& file1, std::pair<fs::path, uint16_t> const& file2)
		                  {
			                  return file1.second < file2.second;
		                  });

		//Copy all the files into the new file
		for (auto const &path_: files_to_concat | std::views::keys)//I couldn't get ranges to work (actually (auto const &path_: files_to_concat | std::views::keys) works on clang). However, msvc is slooooow at getting new stuff.
		{
			std::ifstream input{ path_ };
			input.seekg(0, std::ios::end);
			input.seekg(static_cast<int>(HEADER_OFFSET::MAX));
			
			while (!input.eof())//fill input with file at path_
			{
				auto buffer = std::make_unique<std::byte[]>(MiB_to_B(1));
				input.read(reinterpret_cast<char*>(buffer.get()), sizeof(buffer));
				try
				{
					try_throw_IO_error(input.rdstate(), path_);
				}
				catch (ErrorException const& e)
				{
					fs::remove(options_.filename_out);//cleanup
					throw;
				}

				file.write(reinterpret_cast<char const*>(buffer.get()), input.gcount());
				try
				{
					try_throw_IO_error(file.rdstate(), options_.filename_out.string());
				}
				catch (ErrorException const& e)
				{
					fs::remove(options_.filename_out);//cleanup
					throw;
				}
			}
		}


		return options_.filename_out;
	}
};
