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
};

struct NonCompBlock //§ 3.2.4
{
    /* LEN is the number of data bytes in the block */
    uint16_t LEN;
    /* NLEN is the one's complement of LEN */
    uint16_t NLEN;
};

struct CompBlock
{
    uint8_t HLIT : 5;
    uint8_t HDIST : 5;
    uint8_t HCLEN : 4;
};

export class DeflateBlock
{
private:
    std::pmr::vector<std::byte> buffer_;
};

export class DeflateModel
{
public:
    using block_type = DeflateBlock;
    using data_type = std::pmr::vector<std::byte>;

    explicit DeflateModel(std::span<Sym const> const data, CompPreset preset, std::pmr::memory_resource* mr = std::pmr::get_default_resource())
        : memory_resource{mr},
          data{reinterpret_cast<std::byte const *>(data.data()), data.size_bytes()},
          compressor{data, (preset == CompPreset::COMP_MAX) ? CompPreset::COMP_8 : preset} //COMP_MAX would produce distances up to 64Ki
    {

    }

    explicit DeflateModel(std::span<Sym const> const data, std::pmr::memory_resource* mr = std::pmr::get_default_resource())
        : memory_resource{mr},
          data{reinterpret_cast<std::byte const *>(data.data()), data.size_bytes()},
          compressor{ data }
    {

    }

    auto compress(block_type& out_data) -> void
    {

    }

private:
    std::pmr::memory_resource* memory_resource;
    std::span<std::byte const> const data;
    LZ77Model compressor;
};
