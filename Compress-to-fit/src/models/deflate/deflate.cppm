/*
*   Copyright (C) 2026 Roan Bukaci
*   SPDX-License-Identifier: GPL-3.0
*
*   Implement the Deflate algorithm as defined in RFC 1951
*   See https://www.rfc-editor.org/info/rfc1951
*/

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
        refill();
        return val;
    }
private:
    std::span<std::byte const> input;
    size_t pos{};
    uint64_t buf{};
    uint8_t n{};


    auto refill() -> void
    {
        while (n < 64 and pos < input.size())
        {
            buf |= static_cast<uint64_t>(input[pos++]) << 8; //OR the input in the buf
            n += 8;
        }
    }

    auto discard(uint8_t const len) -> void
    {
        buf >>= len;
        n -= len;
    }
};

struct NonCompBlock //§ 3.2.4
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




class Header //§ 3.2.3
{
private:
    /* BFINAL is set if and only if this is the last block of the data set */
    uint8_t BFINAL : 1;
    /*
    00 - no compression
    01 - compressed with fixed Huffman codes
    10 - compressed with dynamic Huffman codes
    11 - reserved (error)
    */
    uint8_t BTYPE : 2;

    std::variant<NonCompBlock, DynCompBlock, FixedCompBlock> block;
};

export class DeflateBlock
{
    constexpr explicit DeflateBlock(std::span<std::byte const> const data, std::pmr::memory_resource* memory_resource = std::pmr::get_default_resource())
        : buffer_(memory_resource)
    {
        /*TODO*/

    }

    constexpr explicit DeflateBlock(std::pmr::memory_resource* memory_resource = std::pmr::get_default_resource())
        : buffer_(memory_resource)
    {

    }
private:
    Header header{};
    std::pmr::vector<std::byte> buffer_;
};

/**
 * @note How the FUCK do I keep 32Ki of previous processed input stream without going single thread???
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
          lz77model{ data },
          reader{ this->data }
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
    std::optional<BitReader> reader;
};
