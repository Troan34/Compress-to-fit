/*
*   Copyright (C) 2026 Roan Bukaci
*   SPDX-License-Identifier: GPL-3.0
*
*   Implement the Deflate algorithm as defined in RFC 1951
*   See https://www.rfc-editor.org/info/rfc1951
*/
module;
#include "../../common/sink.hpp"
#include <cassert>
#include <utility>
export module models.deflate;
import models.lz77;
import util;
import std.compat;
import parser;
import containers;

/**
 * @brief Utility bit reader
 */
class BitReader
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

    auto get(uint8_t const len) -> size_t
    {
        auto const val = peek(len);
        discard(len);
        return val;
    }

    /**
     * @brief Discard number of bytes, always discards current byte
     * @param n number of bytes, other than the current, do discard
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
     * @pre len < 64
     * @post refilled buffer
     */
    auto discard(uint8_t const len) -> void
    {
        buf >>= len;
        set_buf_bits -= len;
        refill();
    }
};

struct LenEntry
{
    uint16_t base;
    uint8_t extra;
};
constexpr auto make_len_table()
{
    std::array<LenEntry, 29> table{};
    auto base = 3UZ;
    for (auto i = 0UZ; i < table.size() - 1; i++)
    {
        auto const extra = i < 8 ? 0 : (i - 4) / 4;
        table[i] = { .base=static_cast<std::uint16_t>(base), .extra=static_cast<std::uint8_t>(extra) };
        base += 1UZ << extra;
    }
    table[28] = { .base=258, .extra=0 };
    return table;
}


struct DistEntry
{
    uint16_t base;
    uint8_t extra;
};
constexpr auto make_dist_table()
{
    std::array<DistEntry, 30> table{};
    auto base = 1UZ;
    for (auto i = 0UZ; i < table.size(); i++)
    {
        auto const extra = i < 4 ? 0 : (i - 2) / 2;
        table[i] = { .base=static_cast<std::uint16_t>(base), .extra=static_cast<std::uint8_t>(extra) };
        base += 1UZ << extra;
    }
    return table;
}

constexpr auto reverse_bits(auto value, uint8_t const length) -> decltype(value) {
    decltype(value) reversed = 0UZ;
    for (auto i = 0UZ; i < length; ++i)
    {
        reversed = (reversed << 1U) | (value & 1U);
        value >>= 1U;
    }
    return reversed;
}


constexpr auto MAX_BITS = 15U;

struct Code
{
    uint16_t bits;
    uint8_t len;
};
/**
 * @brief Produce codes from the bit length of each symbol as described by § 3.2.4
 * @tparam N number of symbols
 * @param lengths bit lengths of the symbols
 */
template <size_t N>
constexpr auto make_codes(std::array<uint8_t, N> const &lengths) -> std::array<Code, N>
{
    std::array<size_t, MAX_BITS + 1> bit_len_counts{};
    for (auto const len : lengths)
    {
        ++bit_len_counts[len];
    }
    bit_len_counts[0] = 0UZ;

    std::array<size_t, MAX_BITS + 1 + 1> next_code{};
    auto code = 0UZ;
    for (auto bits = 1UZ; bits <= MAX_BITS; bits++)
    {
        code = (code + bit_len_counts[bits - 1]) << 1;
        next_code[bits] = code;
    }

    std::array<Code, N> codes{};
    for (auto n = 0UZ; n <= lengths.size(); n++)
    {
        auto len = lengths[n];
        if (len != 0)
        {
            codes[n] = { reverse_bits(next_code[len], len), len };
            ++next_code[len];
        }
    }
    return codes;
}

/**
 * @brief Produce code lengths for BTYPE=01 blocks as described in § 3.2.6
 */
constexpr auto fixed_code_lengths() -> std::array<uint8_t, 288>
{
    std::array<uint8_t, 288> lengths{};
    auto i = 0UZ;
    for (; i < 144; i++)
    {
        lengths[i] = 8;
    }
    for (; i < 256; i++)
    {
        lengths[i] = 9;
    }
    for (; i < 280; i++)
    {
        lengths[i] = 7;
    }
    for (; i < 288; i++)
    {
        lengths[i] = 8;
    }
    return lengths;
}

constexpr auto len_table = make_len_table();
constexpr auto dist_table = make_dist_table();


struct NoCompBlock //§ 3.2.4
{
    /* LEN is the number of data bytes in the block */
    uint16_t LEN;
    /* NLEN is the one's complement of LEN */
    uint16_t NLEN;
};

struct DynCompBlock //§ 3.2.7
{
    uint16_t HLIT : 5;
    uint16_t HDIST : 5;
    uint16_t HCLEN : 4;
};

struct FixedCompBlock //§ 3.2.6
{
};


struct Header //§ 3.2.3
{
    /* BFINAL is set if and only if this is the last block of the data set */
    uint8_t BFINAL : 1;
    /*
    00 - no compression
    01 - compressed with fixed Huffman codes
    10 - compressed with dynamic Huffman codes
    11 - reserved (error)
    */
    uint8_t BTYPE : 2;

    std::variant<NoCompBlock, DynCompBlock, FixedCompBlock> block;
};

enum BTYPE : uint8_t
{
    NOCOMP = 0b00,
    FIXEDCOMP = 0b01,
    DYNCOMP = 0b10,
    ERROR = 0b11,
};

export class DeflateBlock
{
public:
    constexpr explicit DeflateBlock(std::span<std::byte const> const data, std::pmr::memory_resource* memory_resource = std::pmr::get_default_resource())
        : buffer_{memory_resource},
          reader_{data}
    {
        parse();
    }
    constexpr explicit DeflateBlock(std::pmr::memory_resource* memory_resource = std::pmr::get_default_resource())
        : buffer_{memory_resource}
    {
    }

    [[nodiscard]] constexpr auto header() const { return header_; }
private:
    Header header_{};
    std::pmr::vector<std::byte> buffer_;
    std::optional<BitReader> reader_;

    /**
     * @pre Must be called before BitReader is advanced
     */
    void parse()
    {
        header_.BFINAL = reader_.value().get(1);
        header_.BTYPE = reader_.value().get(2);
        switch (header_.BTYPE)
        {
            case BTYPE::NOCOMP:
            {
                reader_.value().discard_bytes();//§ 3.2.4, first sentence
                uint16_t const len = reader_.value().get(16);
                uint16_t const nlen = reader_.value().get(16);
                header_.block.emplace<NoCompBlock>(len, nlen);
                if (len != ~nlen)
                {
                    report({.message_ID_or_progress = ErrorType::FILE_CORRUPTED,
                            .failure = "DEFLATE LEN is not NLEN one's complement; LEN = " + std::to_string(len) + " NLEN = " + std::to_string(nlen),
                            .compressing = {}});
                }
                break;
            }
            case BTYPE::FIXEDCOMP:
                header_.block.emplace<FixedCompBlock>();
                break;
            case BTYPE::DYNCOMP:
                header_.block.emplace<DynCompBlock>();
                break;
            case BTYPE::ERROR:
                report({.message_ID_or_progress = ErrorType::FILE_CORRUPTED,
                        .failure = "DEFLATE BTYPE == 11",
                        .compressing = {}});
                break;
            default:
                std::unreachable();
        }
    }

};

/**
 * @note How the FUCK do I keep 32KiB of previous processed input stream without going single thread???
 */
export class DeflateModel
{
public:
    using block_type = DeflateBlock;
    using data_type = std::pmr::vector<Sym>;

    explicit DeflateModel(std::span<Sym const> const data, CompPreset const preset, std::pmr::memory_resource* mr = std::pmr::get_default_resource())
        : memory_resource{mr},
          data{reinterpret_cast<std::byte const *>(data.data()), data.size_bytes()},
          lz77model{data, (preset == CompPreset::COMP_MAX) ? CompPreset::COMP_8 : preset} //COMP_MAX would produce distances up to 64Ki
    {
    }

    explicit DeflateModel(std::span<Sym const> const data, std::pmr::memory_resource* mr = std::pmr::get_default_resource())
        : memory_resource{mr},
          data{reinterpret_cast<std::byte const *>(data.data()), data.size_bytes()},
          lz77model{ data }
    {
    }

    auto compress(block_type& out_data) -> void
    {

    }

    auto decompress(data_type& out_data) -> void
    {
        block_type in_data{data};
        if (in_data.header().BTYPE == std::to_underlying(BTYPE::NOCOMP))
        {
            //copy the data to the out buffer
            out_data.reserve(std::get<NoCompBlock>(in_data.header().block).LEN);
            std::memcpy(out_data.data() + 1 + sizeof(NoCompBlock), data.data(), std::get<NoCompBlock>(in_data.header().block).LEN);
        }
    }
private:
    std::pmr::memory_resource* memory_resource;
    std::span<std::byte const> const data;
    LZ77Model lz77model;
};
