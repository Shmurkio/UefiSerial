#pragma once

#include <UefiSerial/Parse.hpp>

#include <concepts>
#include <cstddef>
#include <expected>
#include <string_view>
#include <type_traits>
#include <utility>

namespace UefiSerial
{
    namespace Detail
    {
        using ScanValidator = bool (*)(std::string_view);

        constexpr auto ConsumeLiteral(
            std::string_view& Text,
            std::string_view Literal
        ) noexcept -> bool
        {
            while (!Literal.empty())
            {
                if (!Text.starts_with(Literal.front()))
                {
                    return false;
                }

                Text.remove_prefix(
                    1
                );

                const bool Escaped = Literal.starts_with("{{") || Literal.starts_with("}}");

                Literal.remove_prefix(
                    Escaped ? 2 : 1
                );
            }

            return true;
        }
    }

    struct ScanField
    {
        std::string_view Spec;
        std::string_view After;
        bool Last;

        [[nodiscard]]
        constexpr auto Take(
            std::string_view& Text
        ) const noexcept -> Result<std::string_view>
        {
            if (After.empty())
            {
                return std::exchange(
                    Text,
                    std::string_view{}
                );
            }

            for (std::size_t Index{}; Index < Text.size(); ++Index)
            {
                auto Tail = Text.substr(Index);

                if (Detail::ConsumeLiteral(Tail, After) && (!Last || Tail.empty()))
                {
                    const auto Value = Text.substr(
                        0,
                        Index
                    );

                    Text.remove_prefix(
                        Index
                    );

                    return Value;
                }
            }

            return std::unexpected
            {
                Error::InvalidInput
            };
        }
    };

    template <class T>
    struct Scanner;

    template <Number T>
    struct Scanner<T>
    {
        static constexpr bool BorrowsInput = false;

        [[nodiscard]]
        static constexpr auto Accepts(
            std::string_view Spec
        ) noexcept -> bool
        {
            return Spec.empty() || (std::integral<T> && (Spec == "d" || Spec == "x" || Spec == "X"));
        }

        [[nodiscard]]
        static constexpr auto Read(
            std::string_view& Text,
            ScanField Field
        ) noexcept -> Result<T>
        {
            if constexpr (std::integral<T>)
            {
                if (Field.Spec == "x" || Field.Spec == "X")
                {
                    return Detail::ParsePrefix<T>(
                        Text,
                        16
                    );
                }
            }

            return Detail::ParsePrefix<T>(
                Text
            );
        }
    };

    template <>
    struct Scanner<std::string_view>
    {
        static constexpr bool BorrowsInput = true;

        [[nodiscard]]
        static constexpr auto Accepts(
            std::string_view Spec
        ) noexcept -> bool
        {
            return Spec.empty() || Spec == "s";
        }

        [[nodiscard]]
        static constexpr auto Read(
            std::string_view& Text,
            ScanField Field
        ) noexcept -> Result<std::string_view>
        {
            return Field.Take(
                Text
            );
        }
    };

    template <class T>
    concept Scannable =
        std::same_as<T, std::remove_cvref_t<T>> &&
        std::is_nothrow_move_constructible_v<T> &&
        requires (std::string_view Text, ScanField Field)
        {
            typename std::bool_constant<Scanner<T>::BorrowsInput>;

#ifndef __INTELLISENSE__
            // IntelliSense cannot always evaluate a scanner defined in another header.
            // ScanFormat still validates each field in its consteval constructor.
            typename std::bool_constant<Scanner<T>::Accepts(std::string_view{})>;
#endif

            static_cast<Detail::ScanValidator>(&Scanner<T>::Accepts);

            { Scanner<T>::Accepts(Text) } -> std::same_as<bool>;

            { Scanner<T>::Read(Text, Field) } noexcept -> std::same_as<Result<T>>;
        };
}
