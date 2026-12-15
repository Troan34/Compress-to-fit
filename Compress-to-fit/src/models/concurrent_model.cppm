/*
*   Copyright (C) 2026 Roan Bukaci
*   SPDX-License-Identifier: GPL-3.0
*/
module;
#include "mio/mmap.hpp"
#include "../common/sink.hpp"
export module models.concurrent_model;
import std;
import parser;
import containers;
import util;
namespace fs = std::filesystem;
using namespace std::chrono_literals;

/**
 * @brief Requirements for a model's block
 */
export template <typename T>
concept Block = requires(std::span<std::byte const> const data)
                {
                    Serializable<std::remove_cvref_t<T>>;
                    { T::compressed_size(data) } -> std::same_as<size_t>;
                    { T::uncompressed_size(data) } -> std::same_as<size_t>;
                };

/**
 * @brief Standardize the Model
 */
export template <typename T>
concept Model = requires(T& t, std::span<std::byte const> const data, typename T::block_type& out_blocks, typename T::data_type& out_raw)
                {
                    t.compress(out_blocks);
                    t.decompress(out_raw);
                    requires std::constructible_from<T, std::span<Sym const>, CompPreset, std::pmr::memory_resource*> &&
                             std::constructible_from<T, std::span<Sym const>, std::pmr::memory_resource*>;
                    requires Serializable<std::remove_cvref_t<typename T::data_type>>;
                    requires Block<typename T::block_type>;
                };

constexpr size_t MAX_BLOCK_SIZE = 4_MiB;

/**
 * @brief Execute actions concurrently
 * @tparam M Passed in model
 * @tparam S Passed in ByteSink
 */
export template <Model M, ByteSink S>
class ConcurrentModel
{
public:
    ConcurrentModel(parser::Options const& options, S& sink, StatusSink& status_sink, File& file)
        :   options_{options}, file_{file},
            progress_checker{ [this, &status_sink](std::stop_token st) -> auto {
                check_results(st, std::ref(status_sink));
            }},
            out_data_{sink}, out_raw_{sink},
            thread_pool{options_.concurrency}
    {
        std::unique_lock lock{mutex_};
        n_blocks_ = file_.size_in_file() / std::min(file_.size_in_file() / options_.concurrency, MAX_BLOCK_SIZE);
        if (file_.size_in_file() % MAX_BLOCK_SIZE > 0)
            ++n_blocks_;

        results.reserve(n_blocks_);
    }

    ConcurrentModel(ConcurrentModel const&) = delete;
    auto operator=(ConcurrentModel const&) -> ConcurrentModel& = delete;

    ConcurrentModel(ConcurrentModel&&) = delete;
    auto operator=(ConcurrentModel&&) -> ConcurrentModel& = delete;

    ~ConcurrentModel() = default;

    /**
     * @brief Compress the data
     */
    auto compress() noexcept(false) -> void
    {
        auto const file_size_ = fs::file_size(file_.get_in_file_options().path);
        auto const partition_size = std::min(file_size_ / options_.concurrency, MAX_BLOCK_SIZE);
        auto true_partition_size = 0UZ;
        for (size_t completed_size = 0, seq_num{}; completed_size < file_size_; completed_size += true_partition_size, seq_num++)
        {
            //get the true partition size, i.e. the partition can be cut off at the eof
            true_partition_size = [completed_size, partition_size, file_size_]-> auto
            {
                if (completed_size + partition_size > file_size_)
                {
                    return file_size_ - completed_size;
                }
                return partition_size;
            }();


            auto future = thread_pool.add_task([this, completed_size, true_partition_size, seq_num]//'this' shall be strictly used to access const members, or concurrency capable containers
            {
                std::pmr::vector<Sym> data_for_task{ &memory_resource };
                data_for_task.resize(true_partition_size);

                file_.read(data_for_task, completed_size, true_partition_size);

                auto out_buffer = std::make_unique<typename M::block_type>(&memory_resource);
                out_buffer->reserve(true_partition_size);

                M compressor{ std::span{ data_for_task }, static_cast<CompPreset const>(options_.preset) };
                compressor.compress(*out_buffer);
                out_data_.insert(std::move(out_buffer), seq_num);
            });

            std::unique_lock lock{mutex_};
            results.emplace_back(std::move(future));
        }
    }

    /**
     * @brief Decompress the data.
     *
     * @details The decompression is achieved by considering the first index of the data as the start of the first block.
     *			We then check the compressed_size (i.e. `.first`) for this block and advance that much, by doing this we know the start of the new block.
     */
    auto decompress() noexcept(false) -> void
    {
        mio::basic_mmap_source<std::byte> mmap;
        try
        {
            mmap = { file_.get_in_file_options().path.string(), FILE_HEADER_SIZE, mio::map_entire_file };
        }
        catch (const std::exception& e)
        {
            report({.message_ID_or_progress = ErrorType::DRIVE_ERROR,
                .failure = "Error mapping to \'" + file_.get_in_file_options().path.string(),
                .compressing = {}});
        }

        auto const shared_map = std::make_shared<mio::basic_mmap_source<std::byte>>(std::move(mmap));

        for (size_t i{}, seq_n{}; i < shared_map->size(); seq_n++)
        {
            auto future = thread_pool.add_task(
                [this, i, seq_n, shared_map]
                {
                    std::span const data{reinterpret_cast<Sym const*>(shared_map->begin()), reinterpret_cast<Sym const*>(shared_map->end()) };
                    M decompressor{data.subspan(i)};
                    typename M::data_type buffer{};
                    decompressor.decompress(buffer);
                    out_raw_.insert(std::make_unique<typename M::data_type>(std::move(buffer)), seq_n);
                });

            i += M::block_type::compressed_size({shared_map->data() + i, shared_map->size() - i});

            std::unique_lock lock{mutex_};
            results.emplace_back(std::move(future));
        }
    }

private:
    parser::Options options_;
    FixedPool memory_resource{};
    std::vector<std::future<void>> results;
    std::atomic<size_t> n_blocks_;
    File& file_;
    size_t n_completed_blocks{};
    std::mutex mutex_;//to be used to access results
    std::jthread progress_checker;
    OrderedList<typename M::block_type, S> out_data_;
    OrderedList<typename M::data_type, S> out_raw_;
    ThreadPool thread_pool;


    void check_results(std::stop_token stop, StatusSink& status_sink)
    {
        SinkInstancer sink_instance{status_sink};
        while (!stop.stop_requested())
        {
            std::this_thread::sleep_for(1ms);
            std::unique_lock lock{mutex_};
            std::erase_if(results,
            [this](std::future<void>& result) -> auto
                {
                    if (result.wait_for(0s) == std::future_status::ready)
                    {
                        result.get();
                        n_completed_blocks++;
                        return true;
                    }
                    return false;
                }
            );
            report({.message_ID_or_progress = ProgressType{static_cast<float>(n_completed_blocks) / static_cast<float>(n_blocks_)},
                .failure = {},
                .compressing = !file_.get_in_file_options().header or options_.force_compression,});
        }

        report({.message_ID_or_progress=ProgressType{1.F},
            .failure={},
            .compressing=!file_.get_in_file_options().header or options_.force_compression,});
    }
};
