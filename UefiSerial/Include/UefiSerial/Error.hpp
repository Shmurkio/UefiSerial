#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>

namespace UefiSerial
{
	enum class Error : std::uint8_t
	{
		InvalidConfiguration,
		InvalidStopBits,
		InvalidTimeouts,
		UnsupportedBaudRate,
		DeviceUnavailable,
		WouldBlock,
		Timeout,
		ParityError,
		FramingError,
		OverrunError,
		BreakDetected,
		BufferOverflow,
		ShortWrite,
		InvalidInput,
		OutOfRange
	};

	template <class T = void>
	using Result = std::expected<T, Error>;

	struct ReadError
	{
		Error Reason;
		std::size_t Transferred{};

		[[nodiscard]]
		constexpr auto CanContinueLineRange() const noexcept -> bool
		{
			return
				Reason == Error::InvalidInput ||
				Reason == Error::OutOfRange ||
				Reason == Error::BufferOverflow;
		}
	};

	template <class T>
	using ReadResult = std::expected<T, ReadError>;

	struct WriteError
	{
		Error Reason;
		std::size_t Transferred{};
	};

	using WriteResult = std::expected<std::size_t, WriteError>;
}
