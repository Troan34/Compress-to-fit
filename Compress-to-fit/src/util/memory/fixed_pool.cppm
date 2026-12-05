/*
*   Copyright (C) 2026 Roan Bukaci
*   SPDX-License-Identifier: GPL-3.0
*
*   Memory pool for repetitive and (mostly) fixed size allocations
*/

export module util.buffer_pool;
import std;

class MemoryChunks
{
public:
    MemoryChunks() = default;
    MemoryChunks(MemoryChunks const& other) = delete;
    auto operator=(MemoryChunks const& other) -> MemoryChunks& = delete;

    MemoryChunks(MemoryChunks&& other) noexcept = delete;
    auto operator=(MemoryChunks&& other) noexcept -> MemoryChunks& = delete;

    ~MemoryChunks()
    {
        for (auto i = 0UZ; i < chunks.size(); ++i)
        {
            if (chunks[i])
            {
                ::operator delete(chunks[i], std::align_val_t{ sizes_and_alignment[i].second });
            }
        }
    }

    auto get_suitable(std::size_t const size, std::size_t const alignment) -> void*
    {
        {
            std::shared_lock lock{chunk_mutex};
            for (auto i = 0UZ; i < chunks.size(); ++i)
            {
                if (is_unallocated[i] and
                    sizes_and_alignment[i].first >= size and
                    sizes_and_alignment[i].second == alignment)
                {
                    return chunks[i];
                }
            }
        }

        void* new_chunk = ::operator new (size, std::align_val_t{ alignment });
        {
            std::unique_lock lock {chunk_mutex};
            chunks.push_back(new_chunk);
            sizes_and_alignment.emplace_back(size, alignment);
            is_unallocated.emplace_back(false);
        }
        return new_chunk;
    }

    auto release_chunk(void* ptr, std::size_t const size, std::size_t const alignment) -> void
    {
        std::unique_lock lock{chunk_mutex};//Just own the thing, it won't last much
        for (auto i = 0UZ; i < chunks.size(); ++i)
        {
            if (chunks[i] == ptr and is_unallocated[i])//we put an allocated check because I can be stupid and delete the same ptr
            {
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
    auto do_allocate(std::size_t const size, std::size_t const alignment) -> void* override
    {
        return chunks.get_suitable(size, alignment);
    }

    auto do_deallocate(void* ptr, std::size_t size, std::size_t alignment) -> void override
    {
        chunks.release_chunk(ptr, size, alignment);
    }

    [[nodiscard]] auto do_is_equal(memory_resource const& other) const noexcept -> bool override
    {
        return this == std::addressof(other);
    }

    MemoryChunks chunks;
};