/*
*   Copyright (C) 2026 Roan Bukaci
*   SPDX-License-Identifier: GPL-3.0
*
*   Implements a stateful bit reader
*/

export module util.bitreader;
export import util.core_utils;
import std.compat;

/**
 * @brief Stateful bit reader
 */
export class BitReader
{
public:
    explicit BitReader(std::span<std::byte const> const input)
        : input(input)
    {
        refill();
    }

    /**
     * @brief Peek at len bits
     */
    [[nodiscard]] auto peek(uint8_t const len) const -> size_t
    {
        return buf & ((1ULL << len) - 1); //Get len bits
    }

    /**
     * @brief Read len bits
     * @pre @p len < number of bits representing size_t
     */
    auto get(uint8_t const len) -> size_t
    {
        auto const val = peek(len);
        discard(len);
        return val;
    }

    /**
     * @brief Discard number of bytes, always discards current byte
     * @param n number of bytes, other than the current, to discard
     */
    auto discard_bytes(size_t n = 0) -> void
    {
        if (n >= sizeof(buf)) //n spans at least one whole buffer
        {
            buf = 0;
            set_buf_bits = 0;
            pos += n;
            refill();
        }
        else //n requires a partial buffer deletion
        {
            auto discarded_bits = set_buf_bits & 0b111; // clean this byte
            while (n > 0)
            {
                discarded_bits += 8;
                n--;
            }
            discard(discarded_bits);
        }
    }
private:
    std::span<std::byte const> input;
    size_t pos{};
    size_t buf{};
    uint8_t set_buf_bits{};


    auto refill() -> void
    {
        while (set_buf_bits <= 56 and pos < input.size())
        {
            buf |= static_cast<size_t>(input[pos++]) << set_buf_bits; //OR the input in the buf
            set_buf_bits += 8;
        }
    }

    /**
     * @brief Discard bits
     * @pre @p len < number of bits representing size_t
     * @post refilled buffer
     */
    auto discard(uint8_t const len) -> void
    {
        buf >>= len;
        set_buf_bits -= len;
        refill();
    }
};