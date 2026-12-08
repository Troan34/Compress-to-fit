#include <catch2/catch_test_macros.hpp>

import std.compat;
import util;

TEST_CASE("Count matching substring size", "[util]")
{
	std::array arr1{ 0, 2, 4, 12 };
	std::array arr2{ 0, 2, 2, 31, 312, 234 };

	REQUIRE(count_equal(std::span<int const>{arr1}, std::span<int const>{arr2}, 10) == 2);
	REQUIRE(count_equal(std::span<int const>{arr1}, std::span<int const>{arr2}, 0) == 0);
	REQUIRE(count_equal(std::span<int const>{arr1}, std::span<int const>{arr2}, 1) == 1);

	std::array arr3{ 0, 2, 2, 31, 312, 234 };
	REQUIRE(count_equal(std::span<int const>{arr2}, std::span<int const>{arr3}, 3) == 3);//test post
}

TEST_CASE("Verify to_bytes[_le] utils", "[util]")
{
	float f32_lowest = std::numeric_limits<float>::lowest();//1 11111110 11111111111111111111111
	float f32_highest = std::numeric_limits<float>::max();//0x7F7FFFFF
	double f64_lowest = std::numeric_limits<double>::lowest();//0xFFEFFFFFFFFFFFFF
	double f64_highest = std::numeric_limits<double>::max();//0x7FEFFFFFFFFFFFFF
	int i32_lowest = std::numeric_limits<int>::lowest();//0x80000000
	int i32_highest = std::numeric_limits<int>::max();//0x7FFFFFFF
	unsigned char u8_lowest = std::numeric_limits<unsigned char>::lowest();//0x00
	unsigned char u8_highest = std::numeric_limits<unsigned char>::max();//0xFF
	static_assert(sizeof(float) == 4, "float size unexpected");
	static_assert(sizeof(double) == 8, "double size unexpected");
	static_assert(sizeof(int) == 4, "int size unexpected");

	/*
	REQUIRE(0xFF_B == static_cast<std::byte>(0xFF));
	constexpr auto expected_f32l = std::array{0b1111'1111_B, 0b0111'1111_B, 0b1111'1111_B, 0b1111'1111_B};
	REQUIRE(std::ranges::equal(as_bytes(f32_lowest), expected_f32l));
	constexpr auto expected_f32h = std::array{0x7F_B, 0x7F_B, 0xFF_B, 0xFF_B};
	REQUIRE(std::ranges::equal(as_bytes(f32_highest), expected_f32h));
	constexpr auto expected_f64l = std::array{0xFF_B, 0xEF_B, 0xFF_B, 0xFF_B, 0xFF_B, 0xFF_B, 0xFF_B, 0xFF_B};
	REQUIRE(std::ranges::equal(as_bytes(f64_lowest), expected_f64l));
	constexpr auto expected_f64h = std::array{0x7F_B, 0xEF_B, 0xFF_B, 0xFF_B, 0xFF_B, 0xFF_B, 0xFF_B, 0xFF_B};
	REQUIRE(std::ranges::equal(as_bytes(f64_highest), expected_f64h));
	constexpr auto expected_i32l = std::array{0x80_B, 0x00_B, 0x00_B, 0x00_B};
	REQUIRE(std::ranges::equal(as_bytes(i32_lowest), expected_i32l));
	constexpr auto expected_i32h = std::array{0x7F_B, 0xFF_B, 0xFF_B, 0xFF_B};
	REQUIRE(std::ranges::equal(as_bytes(i32_highest), expected_i32h));
	constexpr auto expected_u8l = std::array{0x00_B};
	REQUIRE(std::ranges::equal(as_bytes(u8_lowest), expected_u8l));
	constexpr auto expected_u8h = std::array{0xFF_B};
	REQUIRE(std::ranges::equal(as_bytes(u8_highest), expected_u8h));*/
}