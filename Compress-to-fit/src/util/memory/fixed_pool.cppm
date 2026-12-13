/*
*   Copyright (C) 2026 Roan Bukaci
*   SPDX-License-Identifier: GPL-3.0
*
*   Memory pool for repetitive and (mostly) fixed size allocations
*/
module;
#include <assert.h>
export module util.buffer_pool;
import std;

class MemoryChunks
{
public:
    constexpr MemoryChunks() = default;
    constexpr MemoryChunks(MemoryChunks const& other) = delete;
    constexpr auto operator=(MemoryChunks const& other) -> MemoryChunks& = delete;

    constexpr MemoryChunks(MemoryChunks&& other) noexcept = delete;
    constexpr auto operator=(MemoryChunks&& other) noexcept -> MemoryChunks& = delete;

    constexpr ~MemoryChunks()
    {
        for (auto i = 0UZ; i < chunks.size(); ++i)
        {
            if (chunks[i])
            {
                ::operator delete(chunks[i], std::align_val_t{ sizes_and_alignment[i].second });
            }
        }
    }

    constexpr auto get_suitable(std::size_t const size, std::size_t const alignment) -> void*
    {
        {
            std::size_t least_big_chunk = 0;
            bool flag = false;

            try_again:
            std::shared_lock shared_lock{chunk_mutex};
            for (auto i = 0UZ; i < chunks.size(); ++i)
            {
                if (is_unallocated[i] and
                    sizes_and_alignment[i].first >= size and
                    sizes_and_alignment[i].second == alignment and
                    sizes_and_alignment[i].first <= sizes_and_alignment[least_big_chunk].first)
                {
                    least_big_chunk = i;
                    flag = true;
                }
            }
            if (flag)
            {
                assert(least_big_chunk < chunks.size());

                shared_lock.unlock();
                std::unique_lock lock{chunk_mutex};
                if (!is_unallocated[least_big_chunk])
                {
                    lock.unlock();
                    goto try_again;
                }
                is_unallocated[least_big_chunk] = false;
                return chunks[least_big_chunk];
            }
        }

        void* new_chunk = ::operator new (size, std::align_val_t{ alignment });
        {
            std::unique_lock lock{chunk_mutex};
            chunks.push_back(new_chunk);
            sizes_and_alignment.emplace_back(size, alignment);
            is_unallocated.push_back(false);
        }
        return new_chunk;
    }

    constexpr auto release_chunk(void* ptr) -> void
    {
        std::unique_lock lock{chunk_mutex};
        for (auto i = 0UZ; i < chunks.size(); ++i)
        {
            if (chunks[i] == ptr)
            {
                assert(!is_unallocated[i]);
                is_unallocated[i] = true;
                break;
            }
        }
    }
private:
    std::vector<bool> is_unallocated;
    //first is size, second is alignment
    std::vector<std::pair<std::size_t, std::size_t>> sizes_and_alignment;
    std::vector<void*> chunks;
    std::shared_mutex chunk_mutex;
};
/**
 * @brief A stupid but good enough for our use case memory pool, wrapper around MemoryChunks
 * @details Use if you need a small number of massive fixed size buffers (output buffers usually)
 */
export class FixedPool : public std::pmr::memory_resource
{
private:
    constexpr auto do_allocate(std::size_t const size, std::size_t const alignment) -> void* override
    {
        return chunks.get_suitable(size, alignment);
    }

    constexpr auto do_deallocate(void* ptr, std::size_t size, std::size_t alignment) -> void override
    {
        chunks.release_chunk(ptr);
    }

    [[nodiscard]] constexpr auto do_is_equal(memory_resource const& other) const noexcept -> bool override
    {
        return this == std::addressof(other);
    }

    MemoryChunks chunks;
};