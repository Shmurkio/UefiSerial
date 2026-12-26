#pragma once

#include <UefiSerial/Scanner.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <optional>
#include <ranges>
#include <string_view>
#include <tuple>
#include <utility>

namespace UefiSerial
{
    template <Scannable... Ts>
    requires (sizeof...(Ts) > 0)
    class ScanFormat final
    {
        static constexpr auto Count = sizeof...(Ts);

        using Output = std::tuple<Ts...>;
        using Storage = std::tuple<std::optional<Ts>...>;

        struct Part
        {
            using Reader = Result<> (*)(
                std::string_view&,
                const Part&,
                Storage&
            ) noexcept;

            ScanField Field{};
            Reader Read{};
            std::size_t Width{};
            char Align{};
            char Fill{ ' ' };
        };

    public:
        static constexpr bool BorrowsInput = (Scanner<Ts>::BorrowsInput || ...);

        template <std::size_t N>
        consteval ScanFormat(
            const char (&Pattern)[N]
        )
        {
            constexpr std::array<Detail::ScanValidator, Count> Accepts
            {
                Scanner<Ts>::Accepts...
            };

            constexpr auto Readers = []<std::size_t... I>(
                std::index_sequence<I...>
            )
            {
                return std::array
                {
                    &ReadField<I>...
                };
            }(std::index_sequence_for<Ts...>{});

            std::string_view Rest
            {
                Pattern,
                N - 1
            };

            if (Pattern[N - 1] != '\0' || Rest.find_first_of("\r\n\0", 0, 3) != Rest.npos)
            {
                std::abort();
            }

            Prefix_ = TakeLiteral(
                Rest
            );

            std::array<bool, Count> Used{};
            bool Numbered{};

            for (std::size_t i{}; i < Count; ++i)
            {
                if (!Rest.starts_with('{'))
                {
                    std::abort();
                }

                Rest.remove_prefix(
                    1
                );

                const auto End = Rest.find_first_of(
                    "{}"
                );

                if (End == Rest.npos || Rest[End] != '}')
                {
                    std::abort();
                }

                const auto Body = Rest.substr(
                    0,
                    End
                );

                Rest.remove_prefix(
                    End + 1
                );

                const auto Colon = Body.find(
                    ':'
                );

                const auto Id = Body.substr(
                    0,
                    Colon
                );

                const bool HasIndex = !Id.empty();

                if (i != 0 && HasIndex != Numbered)
                {
                    std::abort();
                }

                Numbered = HasIndex;

                auto Index = i;

                if (Numbered)
                {
                    const auto Parsed = UefiSerial::Parse<std::size_t>(
                        Id
                    );

                    if (!Parsed || *Parsed >= Count || Used[*Parsed] || (Id.size() > 1 && Id.front() == '0'))
                    {
                        std::abort();
                    }

                    Index = *Parsed;
                    Used[Index] = true;
                }

                auto& P = Parts_[i];

                P.Read = Readers[Index];

                if (Colon != Body.npos)
                {
                    ParseSpec(
                        P,
                        Body.substr(Colon + 1)
                    );
                }

                P.Field.After = TakeLiteral(Rest);
                P.Field.Last = i + 1 == Count;

                if (!Accepts[Index](P.Field.Spec) || (!P.Field.Last && P.Field.After.empty() && P.Width == 0))
                {
                    std::abort();
                }
            }

            if (!Rest.empty())
            {
                std::abort();
            }
        }

        template <Detail::TextInput R>
        requires (!BorrowsInput || std::ranges::borrowed_range<R>)
        [[nodiscard]]
        constexpr auto Parse(
            R&& Input
        ) const noexcept -> Result<Output>
        {
            auto Text = Detail::AsText(
                std::forward<R>(Input)
            );

            if (!Detail::ConsumeLiteral(Text, Prefix_))
            {
                return std::unexpected
                {
                    Error::InvalidInput
                };
            }

            Storage Values;

            for (const auto& P : Parts_)
            {
                if (const auto Status = P.Read(Text, P, Values); !Status)
                {
                    return std::unexpected
                    {
                        Status.error()
                    };
                }
            }

            if (!Text.empty())
            {
                return std::unexpected
                {
                    Error::InvalidInput
                };
            }

            return std::apply(
                [](auto&... Slots)
                {
                    return Output
                    {
                        std::move(*Slots)...
                    };
                },
                Values
            );
        }

    private:
        static constexpr auto ParseSpec(
            Part& P,
            std::string_view Spec
        ) -> void
        {
            constexpr std::string_view Alignments = "<>^";

            if (Spec.size() >= 2 && Alignments.contains(Spec[1]))
            {
                P.Fill = Spec.front();

                Spec.remove_prefix(1);
            }

            if (!Spec.empty() && Alignments.contains(Spec.front()))
            {
                P.Align = Spec.front();

                Spec.remove_prefix(1);
            }

            if (!Spec.empty() && Spec.front() >= '0' && Spec.front() <= '9')
            {
                const auto Width = Detail::ParsePrefix<std::size_t>(
                    Spec
                );

                if (!Width || *Width == 0)
                {
                    std::abort();
                }

                P.Width = *Width;
            }

            if (P.Align && !P.Width)
            {
                std::abort();
            }

            P.Field.Spec = Spec;
        }

        template <class T>
        static constexpr auto Unpad(
            std::string_view& Text,
            const Part& P
        ) noexcept -> bool
        {
            if (!P.Align)
            {
                return true;
            }

            const auto Left = Text.find_first_not_of(
                P.Fill
            );

            if (Left == Text.npos)
            {
                if (!Number<T> || P.Fill != '0')
                {
                    Text.remove_prefix(
                        Text.size()
                    );
                }

                return true;
            }

            const auto Right = Text.size() - 1 - Text.find_last_not_of(P.Fill);

            if (P.Align == '^' && (Right < Left || Right - Left > 1))
            {
                return false;
            }

            if (P.Align != '<')
            {
                Text.remove_prefix(
                    Left
                );
            }

            if (P.Align != '>')
            {
                Text.remove_suffix(
                    Right
                );
            }

            return true;
        }

        template <std::size_t I>
        static constexpr auto ReadField(
            std::string_view& Text,
            const Part& P,
            Storage& Values
        ) noexcept -> Result<>
        {
            using T = std::tuple_element_t<I, Output>;

            auto Input = Text;
            auto Field = P.Field;

            if (P.Width)
            {
                if (Text.size() < P.Width)
                {
                    return std::unexpected
                    {
                        Error::InvalidInput
                    };
                }

                Input = Text.substr(
                    0,
                    P.Width
                );

                Text.remove_prefix(
                    P.Width
                );

                if (!Unpad<T>(Input, P))
                {
                    return std::unexpected
                    {
                        Error::InvalidInput
                    };
                }

                Field.After = {};
                Field.Last = true;
            }

            auto Value = Scanner<T>::Read(
                Input,
                Field
            );

            if (!Value)
            {
                return std::unexpected
                {
                    Value.error()
                };
            }

            if (!P.Width)
            {
                Text = Input;
            }
            else if (!Input.empty())
            {
                return std::unexpected
                {
                    Error::InvalidInput
                };
            }

            if (!Detail::ConsumeLiteral(Text, P.Field.After))
            {
                return std::unexpected
                {
                    Error::InvalidInput
                };
            }

            std::get<I>(Values).emplace(
                std::move(*Value)
            );

            return {};
        }

        static constexpr auto TakeLiteral(
            std::string_view& Rest
        ) -> std::string_view
        {
            const auto Start = Rest;

            while (!Rest.empty())
            {
                if (Rest.starts_with("{{") || Rest.starts_with("}}"))
                {
                    Rest.remove_prefix(
                        2
                    );

                    continue;
                }

                if (Rest.front() == '{')
                {
                    break;
                }

                if (Rest.front() == '}')
                {
                    std::abort();
                }

                Rest.remove_prefix(
                    1
                );
            }

            return Start.substr(
                0,
                Start.size() - Rest.size()
            );
        }

        std::string_view Prefix_;

        std::array<Part, Count> Parts_{};
    };
}
