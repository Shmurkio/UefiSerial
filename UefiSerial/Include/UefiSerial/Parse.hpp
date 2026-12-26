#pragma once

#include <UefiSerial/Error.hpp>

#include <charconv>
#include <concepts>
#include <expected>
#include <span>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace UefiSerial
{
    template <class T>
    concept Number =
        (std::integral<T> || std::floating_point<T>) &&
        requires (const char* First, const char* Last, T& Value)
        {
            std::from_chars(
                First,
                Last,
                Value
            );
        };

    namespace Detail
    {
        template <class R>
        concept TextInput =
            std::is_nothrow_convertible_v<R, std::span<const char>> ||
            std::is_nothrow_convertible_v<R, std::string_view>;

        template <TextInput R>
        [[nodiscard]]
        constexpr auto AsText(
            R&& Input
        ) noexcept -> std::string_view
        {
            if constexpr (std::is_nothrow_convertible_v<R, std::span<const char>>)
            {
                const std::span<const char> Data
                {
                    std::forward<R>(Input)
                };

                std::string_view Text
                {
                    Data
                };

                if constexpr (std::is_bounded_array_v<std::remove_reference_t<R>>)
                {
                    if (Text.ends_with('\0'))
                    {
                        Text.remove_suffix(1);
                    }
                }

                return Text;
            }
            else
            {
                return std::forward<R>(Input);
            }
        }

        template <Number T>
        [[nodiscard]]
        constexpr auto ParsePrefix(
            std::string_view& Text,
            auto... Options
        ) noexcept -> Result<T>
        {
            if (Text.empty())
            {
                return std::unexpected
                {
                    Error::InvalidInput
                };
            }

            T Value{};

            const auto End = Text.data() + Text.size();

            const auto [Next, Status] = std::from_chars(
                Text.data(),
                End,
                Value,
                Options...
            );

            if (Status == std::errc::result_out_of_range)
            {
                return std::unexpected
                {
                    Error::OutOfRange
                };
            }

            if (Status != std::errc{})
            {
                return std::unexpected
                {
                    Error::InvalidInput
                };
            }

            Text = std::string_view
            {
                Next,
                End
            };

            return Value;
        }
    }

    template <Number T, Detail::TextInput R>
    [[nodiscard]]
    constexpr auto Parse(
        R&& Input
    ) noexcept -> Result<T>
    {
        auto Text = Detail::AsText(
            std::forward<R>(Input)
        );

        auto Value = Detail::ParsePrefix<T>(
            Text
        );

        if (Value && !Text.empty())
        {
            return std::unexpected
            {
                Error::InvalidInput
            };
        }

        return Value;
    }
}
