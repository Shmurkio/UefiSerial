#pragma once

#include <cstdint>
#include <intrin.h>
#include <utility>

namespace UefiSerial::Detail::PortIo
{
	enum class Address : std::uint16_t
	{
	};

	[[nodiscard]]
	inline auto Read8(
		Address ReadAddress
	) noexcept -> std::uint8_t
	{
		return __inbyte(
			std::to_underlying(ReadAddress)
		);
	}

	inline auto Write8(
		Address WriteAddress,
		std::uint8_t Value
	) noexcept -> void
	{
		__outbyte(
			std::to_underlying(WriteAddress),
			Value
		);
	}
}
