#pragma once

#include <UefiSerial/Config.hpp>
#include <UefiSerial/Detail/InputView.hpp>
#include <UefiSerial/Detail/Uart.hpp>
#include <UefiSerial/Error.hpp>
#include <UefiSerial/Parse.hpp>
#include <UefiSerial/Scan.hpp>

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace UefiSerial
{
	template <class T>
	concept Byte =
		std::same_as<T, std::byte> ||
		std::same_as<T, char> ||
		std::same_as<T, std::uint8_t> ||
		std::same_as<T, signed char> ||
		std::same_as<T, char8_t>;

	template <class R>
	concept ByteRange =
		std::ranges::input_range<R> &&
		Byte<std::ranges::range_value_t<R>> &&
		!std::is_volatile_v<std::remove_reference_t<std::ranges::range_reference_t<R>>> &&
		std::convertible_to<std::ranges::range_reference_t<R>, std::ranges::range_value_t<R>>;

	template <class R>
	concept BufferRange =
		ByteRange<R> &&
		std::ranges::contiguous_range<R> &&
		std::ranges::sized_range<R> &&
		std::ranges::borrowed_range<R> &&
		std::same_as<std::ranges::range_reference_t<R>, std::ranges::range_value_t<R>&>;

	class Serial final
	{
	public:
		[[nodiscard]]
		static auto Open(
			const Config& Settings = {}
		) noexcept -> Result<Serial>;

		template <BufferRange R>
		[[nodiscard]]
		auto Read(
			R&& Buffer
		) const -> Result<std::span<std::ranges::range_value_t<R>>>
		{
			std::span<std::ranges::range_value_t<R>> View
			{
				Buffer
			};

			return ReadSome(std::as_writable_bytes(View)).transform(
				[View](std::size_t Count)
				{
					return View.first(
						Count
					);
				}
			);
		}

		[[nodiscard]]
		auto ReadText(
			std::span<char> Buffer
		) const -> Result<std::string_view>
		{
			return Read(Buffer).transform(
				[](auto Data)
				{
					return std::string_view
					{
						Data
					};
				}
			);
		}

		template <std::size_t Capacity = 256, ByteRange R>
		[[nodiscard]]
		auto Write(
			R&& Data
		) const -> WriteResult
		{
			if constexpr (std::ranges::contiguous_range<R> && std::ranges::sized_range<R>)
			{
				return Send(
					std::as_bytes(std::span{ Data })
				);
			}
			else
			{
				std::array<std::byte, Capacity> Buffer;
				std::size_t Size{};

				for (std::ranges::range_value_t<R> Value : Data)
				{
					if (Size == Capacity)
					{
						return std::unexpected
						{
							WriteError
							{
								Error::BufferOverflow
							}
						};
					}

					Buffer[Size++] = static_cast<std::byte>(Value);
				}

				return Send(
					std::span{ Buffer }.first(Size)
				);
			}
		}

		template <Detail::TextInput R>
		[[nodiscard]]
		auto WriteText(
			R&& Text
		) const -> WriteResult
		{
			return Write(
				Detail::AsText(std::forward<R>(Text))
			);
		}

		template <std::size_t Capacity = 256, class... Args>
		[[nodiscard]]
		auto Print(
			std::format_string<Args...> Fmt,
			Args&&... Values
		) const -> WriteResult
		{
			return Format<Capacity, false>(
				Fmt,
				std::forward<Args>(Values)...
			);
		}

		template <std::size_t Capacity = 256, class... Args>
		[[nodiscard]]
		auto Println(
			std::format_string<Args...> Fmt,
			Args&&... Values
		) const -> WriteResult
		{
			return Format<Capacity, true>(
				Fmt,
				std::forward<Args>(Values)...
			);
		}

		[[nodiscard]]
		auto CanRead() const noexcept -> bool;

		[[nodiscard]]
		auto CanWrite() const noexcept -> bool
		{
			return Device_.CanWrite();
		}

		[[nodiscard]]
		auto TryRead() const noexcept -> Result<std::uint8_t>;

		[[nodiscard]]
		auto ReadByte() const noexcept -> Result<std::uint8_t>;

		[[nodiscard]]
		auto IsTransmitterEmpty() const noexcept -> bool
		{
			return Device_.IsTransmitterEmpty();
		}

		[[nodiscard]]
		auto TryWrite(
			std::uint8_t Value
		) const noexcept -> Result<>
		{
			return Device_.TryWrite(
				Value
			);
		}

		[[nodiscard]]
		auto WriteByte(
			std::uint8_t Value
		) const noexcept -> Result<>
		{
			return Device_.WriteByte(
				Value
			);
		}

		[[nodiscard]]
		auto Flush() const noexcept -> Result<>
		{
			return Device_.Flush();
		}

		[[nodiscard]]
		auto DiscardInput(
			std::size_t Limit = 4096
		) const noexcept -> ReadResult<std::size_t>;

		[[nodiscard]]
		auto DiscardLine() const noexcept -> ReadResult<std::size_t>
		{
			return Receive(
				{},
				Mode::DiscardLine,
				{}
			);
		}

		template <BufferRange R>
		[[nodiscard]]
		auto ReadExact(
			R&& Buffer
		) const -> ReadResult<std::span<std::ranges::range_value_t<R>>>
		{
			return ReadFrame(
				Buffer,
				Mode::Exact
			);
		}

		template <BufferRange R, Byte T>
		[[nodiscard]]
		auto ReadUntil(
			R&& Buffer,
			T Delimiter
		) const -> ReadResult<std::span<std::ranges::range_value_t<R>>>
		{
			return ReadFrame(
				Buffer,
				Mode::Until,
				static_cast<std::byte>(Delimiter)
			);
		}

		[[nodiscard]]
		auto ReadLine(
			std::span<char> Buffer
		) const -> ReadResult<std::string_view>
		{
			return ReadFrame(Buffer, Mode::Line).transform(
				[](auto Data)
				{
					return std::string_view
					{
						Data
					};
				}
			);
		}

		template <Number T>
		[[nodiscard]]
		auto ReadAs(
			std::span<char> Buffer
		) const -> ReadResult<T>
		{
			return ReadLine(Buffer).and_then(
				[](std::string_view Line)
				{
					return Parse<T>(Line).transform_error(
						[Count = Line.size()](Error Reason)
						{
							return ReadError
							{
								Reason,
								Count
							};
						}
					);
				}
			);
		}

		template <Number T, std::size_t Capacity = 128>
		[[nodiscard]]
		auto ReadAs() const -> ReadResult<T>
		{
			static_assert(
				Capacity > 0
			);

			std::array<char, Capacity> Buffer;

			return ReadAs<T>(
				Buffer
			);
		}

		template <Scannable... Ts>
		[[nodiscard]]
		auto Scan(
			const std::type_identity_t<ScanFormat<Ts...>>& Fmt,
			std::span<char> Buffer
		) const -> ReadResult<std::tuple<Ts...>>
		{
			return ReadLine(Buffer).and_then(
				[&Fmt](std::string_view Line)
				{
					return Fmt.Parse(Line).transform_error(
						[Count = Line.size()](Error Reason)
						{
							return ReadError
							{
								Reason,
								Count
							};
						}
					);
				}
			);
		}

		template <Scannable... Ts>
		requires (!ScanFormat<Ts...>::BorrowsInput)
		[[nodiscard]]
		auto Scan(
			const std::type_identity_t<ScanFormat<Ts...>>& Fmt
		) const -> ReadResult<std::tuple<Ts...>>
		{
			std::array<char, 256> Buffer;

			return Scan<Ts...>(
				Fmt,
				Buffer
			);
		}

		template <std::size_t Capacity = 256>
		[[nodiscard]]
		auto Lines(
			this auto&& Self
		) noexcept
			requires std::is_lvalue_reference_v<decltype(Self)>
		{
			return InputView<std::string_view, Capacity>
			{
				{ &Self }
			};
		}

		template <Number T, std::size_t Capacity = 128>
		[[nodiscard]]
		auto Values(
			this auto&& Self
		) noexcept
			requires std::is_lvalue_reference_v<decltype(Self)>
		{
			return InputView<T, Capacity>
			{
				{ &Self }
			};
		}

		template <std::size_t Capacity, Scannable... Ts>
		[[nodiscard]]
		auto Scans(
			this auto&& Self,
			const std::type_identity_t<ScanFormat<Ts...>>& Fmt
		) noexcept
			requires std::is_lvalue_reference_v<decltype(Self)>
		{
			return InputView<std::tuple<Ts...>, Capacity>
			{
				{
					&Self,
					Fmt
				}
			};
		}

		template <Scannable... Ts>
		[[nodiscard]]
		auto Scans(
			this auto&& Self,
			const std::type_identity_t<ScanFormat<Ts...>>& Fmt
		) noexcept
			requires std::is_lvalue_reference_v<decltype(Self)>
		{
			return Self.template Scans<256, Ts...>(
				Fmt
			);
		}

	private:
		template <class T>
		struct InputReader
		{
			const Serial* Device;

			auto Read(
				std::span<char> Buffer
			) const -> ReadResult<T>
			{
				if constexpr (std::same_as<T, std::string_view>)
				{
					return Device->ReadLine(
						Buffer
					);
				}
				else
				{
					return Device->ReadAs<T>(
						Buffer
					);
				}
			}
		};

		template <Scannable... Ts>
		struct InputReader<std::tuple<Ts...>>
		{
			const Serial* Device;
			ScanFormat<Ts...> Fmt;

			auto Read(
				std::span<char> Buffer
			) const -> ReadResult<std::tuple<Ts...>>
			{
				return Device->Scan<Ts...>(
					Fmt,
					Buffer
				);
			}
		};

		template <class T, std::size_t Capacity>
		using InputView = Detail::InputView<T, Capacity, InputReader<T>>;

		explicit Serial(
			Detail::Uart&& Device,
			bool LineEditing
		) noexcept :
			Device_{ std::move(Device) },
			LineEditing_{ LineEditing }
		{
		}

		[[nodiscard]]
		auto Send(
			std::span<const std::byte> Data
		) const noexcept -> WriteResult;

		template <std::size_t Capacity, bool Newline, class... Args>
		auto Format(
			std::format_string<Args...> Fmt,
			Args&&... Values
		) const -> WriteResult
		{
			static_assert(
				Capacity > 0 && std::in_range<std::ptrdiff_t>(Capacity)
			);

			std::array<char, Capacity + (Newline ? 2 : 0)> Buffer;

			auto [End, Size] = std::format_to_n(
				Buffer.data(),
				static_cast<std::ptrdiff_t>(Capacity),
				Fmt,
				std::forward<Args>(Values)...
			);

			if (std::cmp_greater(Size, Capacity))
			{
				return std::unexpected
				{
					WriteError
					{
						Error::BufferOverflow
					}
				};
			}

			if constexpr (Newline)
			{
				*End++ = '\r';
				*End++ = '\n';
			}

			return Write(
				std::span
				{
					Buffer.data(),
					End
				}
			);
		}

		enum class Mode
		{
			Exact,
			Until,
			Line,
			DiscardLine
		};

		template <BufferRange R>
		auto ReadFrame(
			R&& Buffer,
			Mode Kind,
			std::byte Delimiter = {}
		) const -> ReadResult<std::span<std::ranges::range_value_t<R>>>
		{
			std::span<std::ranges::range_value_t<R>> View
			{
				Buffer
			};

			return Receive(
				std::as_writable_bytes(View),
				Kind,
				Delimiter
			).transform(
				[View](std::size_t Count)
				{
					return View.first(
						Count
					);
				}
			);
		}

		[[nodiscard]]
		auto Receive(
			std::span<std::byte> Buffer,
			Mode Kind,
			std::byte Delimiter
		) const noexcept -> ReadResult<std::size_t>;

		[[nodiscard]]
		auto ReadSome(
			std::span<std::byte> Buffer
		) const noexcept -> Result<std::size_t>;

		Detail::Uart Device_;
		bool LineEditing_{};

		mutable std::optional<Result<std::uint8_t>> Pending_;
		mutable bool SkipLF_{};
		mutable bool PartialLine_{};
	};
}
