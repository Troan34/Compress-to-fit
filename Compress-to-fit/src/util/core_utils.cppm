/*
*   Copyright (C) 2026 Roan Bukaci
*   SPDX-License-Identifier: GPL-3.0
*/

module;
#include "../../src/common/comp_options.hpp"
#include "../../src/common/error_warn_print.hpp"
#include <assert.h>
#ifdef __INTELLISENSE__
#include "../../for_intellisense/everything.hpp"
#endif
export module util.core_utils;

import std.compat;


/*Export stuff from common*/
export using ::CompType;
export using ::CompPreset;
export using ::COMPRESSOR_STR_OPTIONS;


namespace fs = std::filesystem;


export using ::SIZE_FILES_MIN;
export using ::N_FILES_LIMIT;
export inline constexpr char const* FILE_EXTENSION = ".tzf";
export constexpr size_t SIZE_CHUNK = 4ULL * 1024 * 1024;//4MiB


//All of this is COMPLETELY optional, but why not train our metaprogramming. P.S. also C++26 will add parameters_of, but this is what we have to do for now
template <typename not_a_fun>
struct function_traits;//throws if not a fun

template <typename fun, typename... args>
struct function_traits<fun(*)(args...)>
{
	using return_type = fun;

	static constexpr size_t num_args = sizeof...(args);

	template <size_t N>
	using arg = std::tuple_element_t<N, std::tuple<args...>>;//arg will be a "triple tuple", if you will
};




template<typename T>
struct is_vector : std::false_type {};

template<typename T, typename A>
struct is_vector<std::vector<T, A>> : std::true_type {};

template<typename T>
concept is_std_vector = is_vector<T>::value;

export template <typename fun>
concept ptr_size_pred = requires
{
	requires (function_traits<fun>::num_args == 2);
	requires std::is_pointer_v<typename function_traits<fun>::template arg<0>>;
	requires std::is_integral_v<typename function_traits<fun>::template arg<1>>;
};

export template <typename fun>
concept size_pred = std::invocable<fun, size_t>;

/*Export error and warning managers from common*/
export using ::ErrorType;
export using ::throw_error;

export using ::WarningType;
export using ::print_warn;


export template <typename Iter>
struct ForwardIterator
{
	using iterator_concept	=	std::forward_iterator_tag;
	using iterator_category =	std::forward_iterator_tag;
	using value_type		=	std::iterator_traits<Iter>::value_type;
	using difference_type	=	std::iterator_traits<Iter>::difference_type;
	using pointer			=	std::iterator_traits<Iter>::pointer;
	using reference			=	std::iterator_traits<Iter>::reference;

	ForwardIterator(Iter begin_, Iter const end_)
		:iterator(begin_), end(end_)
	{

	}
	Iter iterator;
	Iter const end;

	auto operator++() -> ForwardIterator& { ++iterator; return *this; }
	auto operator++(int) -> ForwardIterator { ForwardIterator temp = *this; ++iterator; return temp; }
	auto operator+=(size_t const size) -> ForwardIterator& { iterator += size; return *this; }


	auto operator*() -> reference { return *iterator; }

	[[nodiscard]] auto operator==(ForwardIterator const& other) const -> bool { return iterator == other.iterator; }
	[[nodiscard]] auto operator!=(ForwardIterator const& other) const -> bool { return iterator != other.iterator; }

	[[nodiscard]] auto reached_end() const -> bool { return iterator >= end; }
	[[nodiscard]] size_t distance_to_end() const { return static_cast<size_t>(end - iterator); }

};


//definition of the symbol type for compression
export struct Sym
{
	unsigned char value;

	constexpr operator unsigned char() const
	{
		return value;
	}

	friend std::istream& operator>>(std::istream& is, Sym& sym)
	{
		is >> sym.value;
		return is;
	}

	auto operator<=>(Sym const&) const = default;

	[[nodiscard]] static constexpr auto max() noexcept
	{
		return std::numeric_limits<decltype(value)>::max();
	}
	[[nodiscard]] static constexpr auto alphabet_size() noexcept
	{
		return max() + 1;
	}

};


/**
* @brief Calculate the power at compile time, to make sure of its correct usage it will be consteval
*/
export [[nodiscard]] consteval auto const_pow(size_t const base, size_t const exponent) noexcept -> size_t
{
	size_t result = 1;
	for (size_t i = 0; i < exponent; i++)
	{
		result *= base;
	}
	return result;
}

export [[nodiscard]] constexpr auto KiB_to_B(size_t const value) -> size_t
{
	assert(value <= std::numeric_limits<size_t>::max() / 1UZ << 10);
	return value << 10;
}

export [[nodiscard]] constexpr auto MiB_to_B(size_t const value) -> size_t
{
	assert(value <= std::numeric_limits<size_t>::max() / 1UZ << 30);
	return value << 20;
}

export [[nodiscard]] constexpr auto GiB_to_B(size_t const value) -> size_t
{
	assert(value <= std::numeric_limits<size_t>::max() / 1UZ << 30);
	return value << 30;
}

export [[nodiscard]] constexpr auto TiB_to_B(size_t const value) -> size_t
{
	assert(value <= std::numeric_limits<size_t>::max() / 1UZ << 40);
	return value << 40;
}

export [[nodiscard]] constexpr auto PiB_to_B(size_t const value) -> size_t
{
	assert(value <= std::numeric_limits<size_t>::max() / 1UZ << 50);
	return value << 50;
}

export [[nodiscard]] constexpr auto EiB_to_B(size_t const value) -> size_t
{
	assert(value <= std::numeric_limits<size_t>::max() / 1UZ << 60);
	return value << 60;
}

export constexpr auto operator""_KiB(unsigned long long const value) -> unsigned long long
{
	return KiB_to_B(value);
}
export constexpr auto operator""_MiB(unsigned long long const value) -> unsigned long long
{
	return MiB_to_B(value);
}
export constexpr auto operator""_GiB(unsigned long long const value) -> unsigned long long
{
	return GiB_to_B(value);
}
export constexpr auto operator""_TiB(unsigned long long const value) -> unsigned long long
{
	return TiB_to_B(value);
}
export constexpr auto operator""_PiB(unsigned long long const value) -> unsigned long long
{
	return PiB_to_B(value);
}
export constexpr auto operator""_EiB(unsigned long long const value) -> unsigned long long
{
	return EiB_to_B(value);
}

export constexpr auto operator""_B(unsigned long long const value) -> std::byte {
	return static_cast<std::byte>(value);
}


/**
 * @brief Counts the number of consecutive equal elements from the start of two spans, up to a specified maximum.
 *
 * @post returned value <= \p max_match
 *
 * @tparam Type The element type in the spans, Type must support equality comparison.
 * @param str1 The first sequence to compare.
 * @param str2 The second sequence to compare.
 * @param max_match Maximum number of elements to compare. Comparison stops when this limit is reached.
 * @return The count of initial consecutive elements that are equal in both spans, constrained by the shorter span length and max_match.
 */
export template <typename T>
[[nodiscard]] constexpr auto count_equal(std::span<const T> const str1, std::span<const T> const str2, size_t const max_match) noexcept
{
	auto const lim = std::min({ str1.size(), str2.size(), max_match });

	if constexpr (std::is_trivially_copyable_v<T> and std::endian::native == std::endian::little)//Defined behavior
	{
		auto const *str1ptr = reinterpret_cast<std::byte const*>(str1.data());
		auto const *str2ptr = reinterpret_cast<std::byte const*>(str2.data());
		auto const nbytes = lim * sizeof(T);

		auto i = 0UZ;
		for (; i + sizeof(size_t) <= lim; i += sizeof(size_t))
		{
			size_t x;
			size_t y;
			std::memcpy(&x, str1ptr + i, sizeof(size_t));
			std::memcpy(&y, str2ptr + i, sizeof(size_t));
			size_t const diff = x ^ y;
			if (diff != 0)
			{
				return (i + (std::countr_zero(diff) / sizeof(size_t))) / sizeof(T);
			}
		}
		for (; i < nbytes; ++i)
		{
			if (str1ptr[i] != str2ptr[i])
			{
				return i / sizeof(T);
			}
		}
		return lim;
	}
	else
	{
		auto const result = std::mismatch(str1.begin(), str1.begin() + lim, str2.begin());
		return std::distance(str1.begin(), result.first);
	}
}

/**
 * @brief Format a `source_location` as a human-readable string
 * @param loc The source_location, better left as default
 * @return Human-readable string
 * @details The resulting string is structured in the following way: \n
 *			@code file: {file_name}({line}:{col}) `{fun_name}` @endcode
 */
export [[nodiscard]] constexpr auto format_sourceloc(std::source_location const loc = std::source_location::current())
{
	return std::string{std::format("file: {}({}:{}) `{}`", loc.file_name(), loc.line(), loc.column(), loc.function_name())};
}


/**
 * @brief Turn a primitive into its byte representation
 */
export template <typename T>
	requires std::is_trivially_copyable_v<T>
constexpr auto as_bytes(T const& val) noexcept -> std::span<std::byte const, sizeof(T)>
{
	return std::as_bytes(std::span<T const, 1>{&val, 1});
}

/**
 * @brief Turn a primitive into a little endian byte representation
 */
export template <typename T>
	requires std::is_trivially_copyable_v<T>
constexpr auto as_bytes_le(T const& val) noexcept -> std::span<std::byte const, sizeof(T)>
{
	auto span = as_bytes(val);
	if constexpr (std::endian::native == std::endian::little)
	{
		return span;
	}
	else
	{
		return {span.rbegin(), span.rend()};
	}
}

