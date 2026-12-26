#pragma once

#include "PortIo.hpp"

#include <cstdint>
#include <utility>

//
// Source: https://www.ti.com/lit/ds/symlink/tl16c550c.pdf
//
namespace UefiSerial::Detail::Registers
{
	enum class Offset : std::uint8_t
	{
		ReceiverBufferRegister = 0x00,
		TransmitterHoldingRegister = 0x00,
		DivisorLatchLow = 0x00,

		InterruptEnableRegister = 0x01,
		DivisorLatchHigh =0x01,

		InterruptIdentification = 0x02,
		FifoControlRegister = 0x02,

		LineControlRegister = 0x03,
		ModemControlRegister = 0x04,
		LineStatusRegister = 0x05,
		ModemStatusRegister = 0x06,
		ScratchRegister = 0x07
	};

	[[nodiscard]]
	constexpr auto AddressOf(
		PortIo::Address Base,
		Offset Register
	) noexcept -> PortIo::Address
	{
		return PortIo::Address
		{
			static_cast<std::uint16_t>(std::to_underlying(Base) + std::to_underlying(Register))
		};
	}

	namespace InterruptEnable
	{
		inline constexpr std::uint8_t ReceivedDataAvailable = 0x01;
		inline constexpr std::uint8_t TransmitHoldingEmpty = 0x02;
		inline constexpr std::uint8_t ReceiverLineStatus = 0x04;
		inline constexpr std::uint8_t ModemStatus = 0x08;
	}

	namespace InterruptId
	{
		inline constexpr std::uint8_t NoInterruptPending = 0x01;
		inline constexpr std::uint8_t IdMask = 0x0E;

		inline constexpr std::uint8_t ModemStatus = 0x00;
		inline constexpr std::uint8_t TransmitHoldingEmpty = 0x02;
		inline constexpr std::uint8_t ReceivedDataAvailable = 0x04;
		inline constexpr std::uint8_t ReceiverLineStatus = 0x06;
		inline constexpr std::uint8_t CharacterTimeout = 0x0C;

		inline constexpr std::uint8_t FifoStatusMask = 0xC0;
		inline constexpr std::uint8_t FifoEnabled = 0xC0;
	}

    namespace FifoControl
    {
        inline constexpr std::uint8_t Enable = 0x01;
        inline constexpr std::uint8_t ClearReceive = 0x02;
        inline constexpr std::uint8_t ClearTransmit = 0x04;
        inline constexpr std::uint8_t DmaMode = 0x08;

        inline constexpr std::uint8_t Trigger1 = 0x00;
        inline constexpr std::uint8_t Trigger4 = 0x40;
        inline constexpr std::uint8_t Trigger8 = 0x80;
        inline constexpr std::uint8_t Trigger14 = 0xC0;
    }

    namespace LineControl
    {
        inline constexpr std::uint8_t DataBits5 = 0x00;
        inline constexpr std::uint8_t DataBits6 = 0x01;
        inline constexpr std::uint8_t DataBits7 = 0x02;
        inline constexpr std::uint8_t DataBits8 = 0x03;

        inline constexpr std::uint8_t OneStopBit = 0x00;
        inline constexpr std::uint8_t ExtendedStop = 0x04;

        inline constexpr std::uint8_t ParityNone = 0x00;
        inline constexpr std::uint8_t ParityOdd = 0x08;
        inline constexpr std::uint8_t ParityEven = 0x18;
        inline constexpr std::uint8_t ParityMark = 0x28;
        inline constexpr std::uint8_t ParitySpace = 0x38;

        inline constexpr std::uint8_t SetBreak = 0x40;
        inline constexpr std::uint8_t DivisorLatchAccess = 0x80;
    }

    namespace ModemControl
    {
        inline constexpr std::uint8_t DataTerminalReady = 0x01;
        inline constexpr std::uint8_t RequestToSend = 0x02;
        inline constexpr std::uint8_t Out1 = 0x04;
        inline constexpr std::uint8_t Out2 = 0x08;
        inline constexpr std::uint8_t Loopback = 0x10;
    }

    namespace LineStatus
    {
        inline constexpr std::uint8_t DataReady = 0x01;
        inline constexpr std::uint8_t OverrunError = 0x02;
        inline constexpr std::uint8_t ParityError = 0x04;
        inline constexpr std::uint8_t FramingError = 0x08;
        inline constexpr std::uint8_t BreakInterrupt = 0x10;
        inline constexpr std::uint8_t TransmitHoldingEmpty = 0x20;
        inline constexpr std::uint8_t TransmitterEmpty = 0x40;
        inline constexpr std::uint8_t ReceiveFifoError = 0x80;
    }

    namespace ModemStatus
    {
        inline constexpr std::uint8_t DeltaClearToSend = 0x01;
        inline constexpr std::uint8_t DeltaDataSetReady = 0x02;
        inline constexpr std::uint8_t TrailingEdgeRingIndicator = 0x04;
        inline constexpr std::uint8_t DeltaCarrierDetect = 0x08;
        inline constexpr std::uint8_t ClearToSend = 0x10;
        inline constexpr std::uint8_t DataSetReady = 0x20;
        inline constexpr std::uint8_t RingIndicator = 0x40;
        inline constexpr std::uint8_t CarrierDetect = 0x80;
    }
}
