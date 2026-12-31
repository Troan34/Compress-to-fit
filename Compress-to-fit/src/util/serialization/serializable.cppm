/*
*   Copyright (C) 2026 Roan Bukaci
*   SPDX-License-Identifier: GPL-3.0
*
*   Implementation of the serializable concept and supporting tools.
*
*   Types implement `T::serializable(ByteSink)` or a free `serializable(T, ByteSink)`
*/
export module util.serializable;
export import util.core_utils;
import std;

/**
 * @brief Concept for ByteSink, that is any type that accepts some data
 */
export template <typename S>
concept ByteSink = requires(S s, std::span<std::byte const> data) {
    { s.append(data) } -> std::same_as<void>;
};

template <typename T, typename S>
concept MemberSerializable = ByteSink<S> && requires(T const& a, S& s)
{
    { a.serialize(s) } -> std::same_as<void>;
};

template <typename T, typename S>
concept FreeSerializable = ByteSink<S> && requires(T const& a, S& s)
{
    { serialize(a, s) } -> std::same_as<void>;
};

export template <typename T, typename S>
concept SerializableTo = MemberSerializable<T, S> || FreeSerializable<T, S>;

struct AnySink
{
    void append(std::span<std::byte const>){}
};

export template <typename T>
concept Serializable = SerializableTo<std::remove_cvref_t<T>, AnySink>;

export template <typename T, ByteSink S>
    requires std::is_trivially_copyable_v<T>
auto serialize(std::span<T> const& obj, S& sink)
{
    sink.append(std::as_bytes(obj));
}

export template <typename T, ByteSink S>
    requires std::is_trivially_copyable_v<T>
auto serialize(std::vector<T> const& obj, S& sink)
{
    sink.append(std::as_bytes(std::span{obj.data(), obj.size()}));
}

export template <typename T, ByteSink S>
    requires std::is_trivially_copyable_v<T>
auto serialize(std::pmr::vector<T> const& obj, S& sink)
{
    sink.append(std::as_bytes(std::span{obj.data(), obj.size()}));
}

export template <typename T, ByteSink S>
    requires std::is_trivially_copyable_v<T>
auto serialize(T const& obj, S& sink)
{
    sink.append(as_bytes_le(obj));
}

/**
 * @brief
 * @tparam T Shall fulfill the SerializableTo concept
 * @tparam S Shall fulfill the ByteSink concept
 * @param obj The object to serialize
 * @param sink Processes the serialization, library provided or user made
 */
export template <typename T, ByteSink S>
auto serialize_to(T& obj, S& sink) -> void {
    if constexpr (MemberSerializable<T, S>) {
        obj.serialize(sink);
    } else if constexpr (FreeSerializable<T, S>) {
        serialize(obj, sink);
    } else {
        static_assert(SerializableTo<T, S>, "T is not serializable to this sink");
    }
}


/**
 * @brief Common ByteSink implementations
 */
export namespace byte_sinks
{
    /**
     * @brief Sink to a std::ostream
     */
    class StreamSink
    {
    public:
        explicit StreamSink(std::ostream& out)
            : out(out)
        {
        }
        ~StreamSink() { flush(); }

        StreamSink(StreamSink const &) = delete;
        auto operator=(StreamSink const &) = delete;

        StreamSink(StreamSink &&) = default;
        auto operator=(StreamSink &&) = delete;

        void append(std::span<std::byte const> data)
        {
            if (data.size() <= buffer.size() - used)
            {
                std::ranges::copy(data, buffer.begin() + used);
                used += data.size();
            }
            else
            {
                auto written_bytes{0UZ};
                while (written_bytes != data.size_bytes())
                {
                    auto const bytes_to_write = std::clamp(buffer.size() - used, 0UZ, data.size() - written_bytes);

                    std::ranges::copy(data.begin() + written_bytes,
                                        data.begin() + written_bytes + bytes_to_write,
                                      buffer.begin() + used);

                    written_bytes += bytes_to_write;
                    used += bytes_to_write;
                    flush();
                }
            }
        }

    private:

        auto flush() noexcept(false) -> void
        {
            out.write(reinterpret_cast<const char*>(buffer.data()), used);
            used = 0;
        }

        std::ostream& out;
        std::array<std::byte, 64_KiB> buffer{};
        std::size_t used{};
    };

    /**
     * @brief Sink to a std::vector
     */
    template <typename Alloc = std::allocator<std::byte>>
    struct VectorSink
    {
        std::vector<std::byte, Alloc>& output;
        void append(std::span<std::byte const> data)
        {
            output.append_range(data);
        }
    };
}

/**
 * @brief Write object to disk
 * @tparam T Shall fulfill the Serializable concept
 * @param[in] obj The object to serialize
 * @param os The file stream where the serialized \p obj is written to
 */
export template<Serializable T>
void write_to_disk(T const& obj, std::ofstream& os)
{
    byte_sinks::StreamSink sink{os};
    serialize_to(obj, sink);
}