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

    ~MemoryChunks()
    {
        for (auto i = 0UZ; i < chunks.size(); ++i)
        {
            if (chunks[i])
            {
                ::operator delete(chunks[i]);
            }
        }
    }

    auto get_suitable(std::size_t const size) -> void*
    {
        {
            std::shared_lock lock {chunk_mutex};
            for (auto i = 0UZ; i < chunks.size(); ++i)
            {
                if (is_unallocated[i] and sizes[i] >= size)
                {
                    return chunks[i];
                }
            }
        }

        void* new_chunk = ::operator new (size);
        {
            std::unique_lock lock {chunk_mutex};
            chunks.push_back(new_chunk);
            sizes.push_back(size);
            is_unallocated.push_back(false);
        }
        return new_chunk;
    }
private:
    std::vector<bool> is_unallocated;
    std::vector<std::size_t> sizes;
    std::vector<void*> chunks;
    std::shared_mutex chunk_mutex;
};

export class BufferPool : public std::pmr::memory_resource
{
private:
    auto do_allocate(std::size_t size, std::size_t alignment) -> void* override
    {

    }

    auto do_deallocate(void* ptr, std::size_t size, std::size_t alignment) -> void override
    {

    }

    [[nodiscard]] auto do_is_equal(memory_resource const& other) const noexcept -> bool override
    {
        return this == std::addressof(other);
    }


    MemoryChunks chunks;
};