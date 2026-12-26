#pragma once

#include <UefiSerial/Config.hpp>
#include <UefiSerial/Error.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>

namespace UefiSerial::Detail::PortIo
{
	enum class Address : std::uint16_t;
}

namespace UefiSerial::Detail::Registers
{
	enum class Offset : std::uint8_t;
}

namespace UefiSerial::Detail
{
	class Uart final
	{
	public:
		[[nodiscard]]
		static auto Open(
			const Config& Settings = {}
		) noexcept -> Result<Uart>;

		Uart(
			const Uart&
		) = delete;

		auto operator=(
			const Uart&
		) -> Uart& = delete;

		Uart(
			Uart&&
		) noexcept = default;

		auto operator=(
			Uart&&
		) noexcept -> Uart& = default;

		[[nodiscard]]
		auto TryRead() const noexcept -> Result<std::uint8_t>;

		[[nodiscard]]
		auto TryWrite(
			std::uint8_t Value
		) const noexcept -> Result<>;

		[[nodiscard]]
		auto CanRead() const noexcept -> bool;

		[[nodiscard]]
		auto CanWrite() const noexcept -> bool;

		[[nodiscard]]
		auto IsTransmitterEmpty() const noexcept -> bool;

		[[nodiscard]]
		constexpr auto ReadTimeout() const noexcept -> std::chrono::milliseconds
		{
			return ReadTimeout_;
		}

		[[nodiscard]]
		auto ReadByte() const noexcept -> Result<std::uint8_t>;

		[[nodiscard]]
		auto WriteByte(
			std::uint8_t Value
		) const noexcept -> Result<>;

		[[nodiscard]]
		auto Write(
			std::span<const std::byte> Buffer
		) const noexcept -> Result<std::size_t>;

		[[nodiscard]]
		auto Flush() const noexcept -> Result<>;

	private:
		explicit constexpr Uart(
			PortIo::Address Address,
			const Config& Settings
		) noexcept :
			Base_{ Address },
			ReadTimeout_{ Settings.ReadTimeout },
			WriteTimeout_{ Settings.WriteTimeout }
		{
		}

		[[nodiscard]]
		auto ReadRegister(
			Registers::Offset Register
		) const noexcept -> std::uint8_t;

		auto WriteRegister(
			Registers::Offset Register,
			std::uint8_t Value
		) const noexcept -> void;

		[[nodiscard]]
		auto Probe() const noexcept -> bool;

		[[nodiscard]]
		auto TestLoopback() const noexcept -> Result<>;

		auto SetFormat(
			std::uint16_t Divisor,
			std::uint8_t Line
		) const noexcept -> void;

		[[nodiscard]]
		auto ReadLineStatus() const noexcept -> std::uint8_t;

		[[nodiscard]]
		auto ConsumeByte(
			std::uint8_t Status
		) const noexcept -> Result<std::uint8_t>;

		PortIo::Address Base_{};

		std::chrono::milliseconds ReadTimeout_{};
		std::chrono::milliseconds WriteTimeout_{};

		mutable std::uint8_t PendingErrors_{};
		mutable bool PreferData_{};
	};
}
