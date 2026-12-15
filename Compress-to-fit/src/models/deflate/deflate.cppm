/*
*   Copyright (C) 2026 Roan Bukaci
*   SPDX-License-Identifier: GPL-3.0
*
*   Implement the Deflate algorithm
*/

export module deflate;
import std.compat;

export class DeflateBlock
{
private:
    uint32_t compressed_length_{};
    uint32_t uncompressed_length_{};
    std::pmr::vector<std::byte> buffer_;
};

