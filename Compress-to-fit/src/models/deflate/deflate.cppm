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

struct Code
{
    uint16_t base;
    uint8_t extra;
};
constexpr auto make_len_table()
{
    std::array<Code, 29> table{};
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

constexpr auto make_dist_table()
{
    std::array<Code, 30> table{};
    auto base = 1UZ;
    for (auto i = 0UZ; i < table.size(); i++)
    {
        auto const extra = i < 4 ? 0 : (i - 2) / 2;
        table[i] = { .base=static_cast<std::uint16_t>(base), .extra=static_cast<std::uint8_t>(extra) };
        base += 1UZ << extra;
    }
    return table;
}

inline constexpr auto len_table = make_len_table();
inline constexpr auto dist_table = make_dist_table();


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

export class DeflateBlock
{
    constexpr explicit DeflateBlock(std::span<std::byte const> const data, std::pmr::memory_resource* memory_resource = std::pmr::get_default_resource())
        : buffer_{memory_resource},
          reader{data}
    {
        parse();
    }
    constexpr explicit DeflateBlock(std::pmr::memory_resource* memory_resource = std::pmr::get_default_resource())
        : buffer_(memory_resource)
    {
    }

private:
    Header header{};
    std::pmr::vector<std::byte> buffer_;
    std::optional<BitReader> reader;

    /**
     * @pre Must be called before BitReader is advanced
     */
    void parse()
    {
        header.BFINAL = reader.value().get(1);
        header.BTYPE = reader.value().get(2);
        switch (header.BTYPE)
        {
            case 0b00:
                header.block.emplace<NoCompBlock>(.LEN = reader.value().get(16), .NLEN = reader.value().get(16));
                auto const [LEN, NLEN] = std::get<NoCompBlock>(header.block);
                if (LEN != ~NLEN)
                {
                    report({.message_ID_or_progress = ErrorType::FILE_CORRUPTED,
                            .failure = "DEFLATE LEN is not NLEN one's complement; LEN = " + std::to_string(LEN) + " NLEN = " + std::to_string(NLEN),
                            .compressing = {}});
                }
                break;
            case 0b01:
                header.block.emplace<FixedCompBlock>();
                break;
            case 0b10:
                header.block.emplace<DynCompBlock>();
                break;
            case 0b11:
                report({.message_ID_or_progress = ErrorType::FILE_CORRUPTED,
                        .failure = "DEFLATE BTYPE == 11",
                        .compressing = {}});
                break;
            default:
                std::unreachable();
        }
    }

    /**
     * @param code > 256
     */
    constexpr auto get_length_from_code(size_t const code)
    {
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

    }
private:
    std::pmr::memory_resource* memory_resource;
    std::span<std::byte const> const data;
    LZ77Model lz77model;
};
