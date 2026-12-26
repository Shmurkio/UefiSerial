#include <UefiSerial/Detail/Uart.hpp>

#include "Registers.hpp"

#include <algorithm>
#include <array>
#include <immintrin.h>
#include <tuple>
#include <utility>

namespace UefiSerial::Detail
{
	namespace
	{
		using namespace Registers;
		using enum Registers::Offset;

		constexpr std::array Bases
		{
			PortIo::Address{ 0x3F8 },
			PortIo::Address{ 0x2F8 },
			PortIo::Address{ 0x3E8 },
			PortIo::Address{ 0x2E8 }
		};

        constexpr std::array Rates
        {
            BaudRate::Baud300,
            BaudRate::Baud600,
            BaudRate::Baud1200,
            BaudRate::Baud2400,
            BaudRate::Baud4800,
            BaudRate::Baud9600,
            BaudRate::Baud19200,
            BaudRate::Baud38400,
            BaudRate::Baud57600,
            BaudRate::Baud115200
        };

        constexpr std::array WordLengths
        {
            LineControl::DataBits5,
            LineControl::DataBits6,
            LineControl::DataBits7,
            LineControl::DataBits8
        };

        constexpr std::array ParityBits
        {
            LineControl::ParityNone,
            LineControl::ParityOdd,
            LineControl::ParityEven,
            LineControl::ParityMark,
            LineControl::ParitySpace
        };

        constexpr std::uint8_t EightNOne =
            LineControl::DataBits8 |
            LineControl::ParityNone |
            LineControl::OneStopBit;

        constexpr std::uint8_t ResetFifos =
            FifoControl::Enable |
            FifoControl::ClearReceive |
            FifoControl::ClearTransmit;

        constexpr std::uint8_t CharacterErrors =
            LineStatus::ParityError |
            LineStatus::FramingError |
            LineStatus::BreakInterrupt;

        constexpr std::uint8_t LatchedErrors =
            CharacterErrors |
            LineStatus::OverrunError;

        constexpr std::uint8_t ReceiveErrors =
            LatchedErrors |
            LineStatus::ReceiveFifoError;

        [[nodiscard]]
        auto PollFor(
            std::chrono::milliseconds Timeout,
            auto Operation
        ) noexcept -> decltype(Operation())
        {
            using Clock = std::chrono::steady_clock;

            constexpr auto Retry = std::unexpected
            {
                Error::WouldBlock
            };

            auto Outcome = Operation();

            if (Outcome != Retry || Timeout == 0ms)
            {
                return Outcome;
            }

            const auto Start = Clock::now();

            do
            {
                _mm_pause();

                const auto Elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - Start);

                if (Elapsed >= Timeout)
                {
                    return std::unexpected
                    {
                        Error::Timeout
                    };
                }

                Outcome = Operation();
            }
            while (Outcome == Retry);

            return Outcome;
        }

        constexpr std::size_t TransmitFifoSize = 16;

        [[nodiscard]]
        auto Transfer(
            std::size_t Size,
            std::chrono::milliseconds Timeout,
            auto Operation
        ) noexcept -> Result<std::size_t>
        {
            using Clock = std::chrono::steady_clock;

            if (Size == 0)
            {
                return std::size_t{};
            }

            const auto Start = Timeout == 0ms ? Clock::time_point{} : Clock::now();
            std::size_t Total{};

            do
            {
                const auto Count = Operation(
                    Total
                );

                if (Count)
                {
                    Total += *Count;

                    if (Total == Size || *Count == 0)
                    {
                        return Total;
                    }
                }
                else
                {
                    if (Count.error() != Error::WouldBlock)
                    {
                        return Count;
                    }

                    if (Timeout == 0ms)
                    {
                        break;
                    }

                    _mm_pause();
                }
            }
            while (
                Timeout == 0ms ||
                std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - Start) < Timeout
            );

            if (Total != 0)
            {
                return Total;
            }

            return std::unexpected
            {
                Timeout == 0ms ? Error::WouldBlock : Error::Timeout
            };
        }

        struct Setup
        {
            PortIo::Address Base;
            std::uint16_t Divisor;
            std::uint8_t LineControl;
        };

        [[nodiscard]]
        constexpr auto Prepare(
            const Config& Settings
        ) noexcept -> Result<Setup>
        {
            const auto PortNumber = std::to_underlying(Settings.Port);
            const auto Rate = std::to_underlying(Settings.BaudRate);
            const auto Bits = std::to_underlying(Settings.DataBits);
            const auto ParityIndex = std::to_underlying(Settings.Parity);

            if (
                PortNumber == 0 || PortNumber > Bases.size() ||
                Bits < 5 || Bits > 8 ||
                ParityIndex >= ParityBits.size() ||
                Settings.FlowControl != FlowControl::None
            )
            {
                return std::unexpected
                {
                    Error::InvalidConfiguration
                };
            }

            if (Settings.ReadTimeout < 0ms || Settings.WriteTimeout < 0ms)
            {
                return std::unexpected
                {
                    Error::InvalidTimeouts
                };
            }

            const auto BaseRate = 1843200U / 16U;

            if (
                !std::ranges::contains(Rates, Settings.BaudRate) ||
                Rate == 0 ||
                BaseRate % Rate != 0 ||
                BaseRate / Rate > 0xFFFF
            )
            {
                return std::unexpected
                {
                    Error::UnsupportedBaudRate
                };
            }

            auto Line = static_cast<std::uint8_t>(WordLengths[Bits - 5] | ParityBits[ParityIndex]);

            if (Settings.StopBits != StopBits::One)
            {
                const auto Extended = Bits == 5 ? StopBits::OneAndHalf : StopBits::Two;

                if (Settings.StopBits != Extended)
                {
                    return std::unexpected
                    {
                        Error::InvalidStopBits
                    };
                }

                Line |= LineControl::ExtendedStop;
            }

            return Setup
            {
                Bases[PortNumber - 1],
                static_cast<std::uint16_t>(BaseRate / Rate),
                Line
            };
        }
	}

    auto Uart::ReadRegister(
        Registers::Offset Register
    ) const noexcept -> std::uint8_t
    {
        return PortIo::Read8(
            Registers::AddressOf(Base_, Register)
        );
    }

    auto Uart::WriteRegister(
        Registers::Offset Register,
        std::uint8_t Value
    ) const noexcept -> void
    {
        PortIo::Write8(
            Registers::AddressOf(Base_, Register),
            Value
        );
    }

    auto Uart::Probe() const noexcept -> bool
    {
        const auto Saved = ReadRegister(
            ScratchRegister
        );

        WriteRegister(
            ScratchRegister,
            0x55
        );

        const auto First = ReadRegister(
            ScratchRegister
        );

        WriteRegister(
            ScratchRegister,
            0xAA
        );

        const auto Second = ReadRegister(
            ScratchRegister
        );

        WriteRegister(
            ScratchRegister,
            Saved
        );

        return First == 0x55 && Second == 0xAA;
    }

    auto Uart::SetFormat(
        std::uint16_t Divisor,
        std::uint8_t Line
    ) const noexcept -> void
    {
        WriteRegister(
            LineControlRegister,
            Line | LineControl::DivisorLatchAccess
        );

        WriteRegister(
            DivisorLatchLow,
            static_cast<std::uint8_t>(Divisor & 0xFF)
        );

        WriteRegister(
            DivisorLatchHigh,
            static_cast<std::uint8_t>(Divisor >> 8)
        );

        WriteRegister(
            LineControlRegister,
            Line
        );
    }

    auto Uart::TestLoopback() const noexcept -> Result<>
    {
        constexpr std::uint8_t Pattern = 0xA5;
        constexpr auto Ready = LineStatus::DataReady | LineStatus::TransmitterEmpty;

        if ((ReadRegister(ModemControlRegister) & ModemControl::Loopback) == 0)
        {
            return std::unexpected
            {
                Error::DeviceUnavailable
            };
        }

        WriteRegister(
            TransmitterHoldingRegister,
            Pattern
        );

        return PollFor(
            10ms,
            [this]() noexcept -> Result<>
            {
                const auto Status = ReadRegister(
                    LineStatusRegister
                );

                if (Status & ReceiveErrors)
                {
                    return std::unexpected
                    {
                        Error::DeviceUnavailable
                    };
                }

                if ((Status & Ready) != Ready)
                {
                    return std::unexpected
                    {
                        Error::WouldBlock
                    };
                }

                if (ReadRegister(ReceiverBufferRegister) != Pattern)
                {
                    return std::unexpected
                    {
                        Error::DeviceUnavailable
                    };
                }

                return {};
            }
        );
    }

    auto Uart::Open(
        const Config& Settings
    ) noexcept -> Result<Uart>
    {
        const auto Plan = Prepare(
            Settings
        );

        if (!Plan)
        {
            return std::unexpected
            {
                Plan.error()
            };
        }

        Uart Device
        {
            Plan->Base,
            Settings
        };

        if (!Device.Probe())
        {
            return std::unexpected
            {
                Error::DeviceUnavailable
            };
        }

        const auto Status = Device.ReadRegister(
            LineStatusRegister
        );

        if (!(Status & LineStatus::TransmitterEmpty) || (!Settings.DiscardInputOnOpen && (Status & LineStatus::DataReady)))
        {
            return std::unexpected
            {
                Error::WouldBlock
            };
        }

        constexpr auto Dlab = LineControl::DivisorLatchAccess;

        const auto OldLine = Device.ReadRegister(
            LineControlRegister
        );

        const auto OldModem = Device.ReadRegister(
            ModemControlRegister
        );

        const auto Line = static_cast<std::uint8_t>(OldLine & ~Dlab);

        Device.WriteRegister(
            LineControlRegister,
            Line
        );

        const auto OldInterrupts = Device.ReadRegister(
            InterruptEnableRegister
        );

        Device.WriteRegister(
            InterruptEnableRegister,
            0
        );

        Device.WriteRegister(
            LineControlRegister,
            Line | Dlab
        );

        const auto Low = Device.ReadRegister(
            DivisorLatchLow
        );

        const auto High = Device.ReadRegister(
            DivisorLatchHigh
        );

        const auto OldDivisor = static_cast<std::uint16_t>(Low | (High << 8));

        const auto Fail = [&](Error Reason) noexcept -> Result<Uart>
        {
            Device.SetFormat(
                OldDivisor,
                Line
            );

            Device.WriteRegister(
                ModemControlRegister,
                OldModem
            );

            Device.WriteRegister(
                InterruptEnableRegister,
                OldInterrupts
            );

            Device.WriteRegister(
                LineControlRegister,
                OldLine
            );

            return std::unexpected
            {
                Reason
            };
        };

        Device.WriteRegister(
            ModemControlRegister,
            ModemControl::Loopback
        );

        Device.SetFormat(
            1,
            EightNOne
        );

        constexpr std::size_t MaxDiscard = 16;
        auto Remaining = Settings.DiscardInputOnOpen ? MaxDiscard : 0;

        while (Device.ReadRegister(LineStatusRegister) & LineStatus::DataReady)
        {
            if (Remaining == 0)
            {
                return Fail(
                    Error::WouldBlock
                );
            }

            std::ignore = Device.ReadRegister(
                ReceiverBufferRegister
            );

            --Remaining;
        }

        if (const auto Test = Device.TestLoopback(); !Test)
        {
            if (
                (Device.ReadRegister(ModemControlRegister) & ModemControl::Loopback) &&
                (Device.ReadRegister(LineStatusRegister) & LineStatus::DataReady)
            )
            {
                std::ignore = Device.ReadRegister(
                    ReceiverBufferRegister
                );
            }

            return Fail(
                Test.error()
            );
        }

        const auto FifoEnabled = [&]() noexcept
        {
            const auto Id = Device.ReadRegister(
                InterruptIdentification
            );

            return (Id & InterruptId::FifoStatusMask) == InterruptId::FifoEnabled;
        };

        const bool FifoWasEnabled = FifoEnabled();

        if (!FifoWasEnabled)
        {
            Device.WriteRegister(
                FifoControlRegister,
                FifoControl::Enable
            );

            if (!FifoEnabled())
            {
                Device.WriteRegister(
                    FifoControlRegister,
                    0
                );

                return Fail(
                    Error::DeviceUnavailable
                );
            }
        }

        Device.SetFormat(
            Plan->Divisor,
            Plan->LineControl
        );

        Device.WriteRegister(
            FifoControlRegister,
            ResetFifos
        );

        Device.WriteRegister(
            ModemControlRegister,
            ModemControl::DataTerminalReady | ModemControl::RequestToSend
        );

        if (Settings.DiscardInputOnOpen)
        {
            using Clock = std::chrono::steady_clock;

            auto QuietSince = Clock::now();

            const auto Drained = PollFor(
                500ms,
                [&]() noexcept -> Result<>
                {
                    const auto Byte = Device.TryRead();

                    if (Byte)
                    {
                        QuietSince = Clock::now();
                    }
                    else if (Byte.error() != Error::WouldBlock)
                    {
                        return std::unexpected
                        {
                            Byte.error()
                        };
                    }
                    else if (Clock::now() - QuietSince >= 50ms)
                    {
                        return {};
                    }

                    return std::unexpected
                    {
                        Error::WouldBlock
                    };
                }
            );

            if (!Drained)
            {
                if (!FifoWasEnabled)
                {
                    Device.WriteRegister(
                        FifoControlRegister,
                        0
                    );
                }

                return Fail(
                    Drained.error()
                );
            }
        }

        return Device;
    }

    auto Uart::ReadLineStatus() const noexcept -> std::uint8_t
    {
        const auto Status = ReadRegister(
            LineStatusRegister
        );

        PendingErrors_ |= Status & LatchedErrors;

        return Status;
    }

    auto Uart::CanRead() const noexcept -> bool
    {
        return (ReadLineStatus() & LineStatus::DataReady) != 0 || PendingErrors_ != 0;
    }

    auto Uart::CanWrite() const noexcept -> bool
    {
        return (ReadLineStatus() & LineStatus::TransmitHoldingEmpty) != 0;
    }

    auto Uart::IsTransmitterEmpty() const noexcept -> bool
    {
        return (ReadLineStatus() & LineStatus::TransmitterEmpty) != 0;
    }

    auto Uart::TryWrite(
        std::uint8_t Value
    ) const noexcept -> Result<>
    {
        if (!CanWrite())
        {
            return std::unexpected
            {
                Error::WouldBlock
            };
        }

        WriteRegister(
            TransmitterHoldingRegister,
            Value
        );

        return {};
    }

    auto Uart::TryRead() const noexcept -> Result<std::uint8_t>
    {
        return ConsumeByte(
            ReadLineStatus()
        );
    }

    auto Uart::ReadByte() const noexcept -> Result<std::uint8_t>
    {
        return PollFor(
            ReadTimeout_,
            [this]() noexcept
            {
                return TryRead();
            }
        );
    }

    auto Uart::WriteByte(
        std::uint8_t Value
    ) const noexcept -> Result<>
    {
        return PollFor(
            WriteTimeout_,
            [this, Value]() noexcept
            {
                return TryWrite(
                    Value
                );
            }
        );
    }

    auto Uart::Write(
        std::span<const std::byte> Buffer
    ) const noexcept -> Result<std::size_t>
    {
        return Transfer(
            Buffer.size(),
            WriteTimeout_,
            [this, Buffer](std::size_t Offset) noexcept -> Result<std::size_t>
            {
                if (!CanWrite())
                {
                    return std::unexpected
                    {
                        Error::WouldBlock
                    };
                }

                const auto Remaining = Buffer.subspan(
                    Offset
                );

                const auto Chunk = Remaining.first(
                    std::min(Remaining.size(), TransmitFifoSize)
                );

                for (const auto Byte : Chunk)
                {
                    WriteRegister(
                        TransmitterHoldingRegister,
                        std::to_integer<std::uint8_t>(Byte)
                    );
                }

                return Chunk.size();
            }
        );
    }

    auto Uart::Flush() const noexcept -> Result<>
    {
        return PollFor(
            WriteTimeout_,
            [this]() noexcept -> Result<>
            {
                if (!IsTransmitterEmpty())
                {
                    return std::unexpected
                    {
                        Error::WouldBlock
                    };
                }

                return {};
            }
        );
    }

    auto Uart::ConsumeByte(
        std::uint8_t Status
    ) const noexcept -> Result<std::uint8_t>
    {
        const auto Ready = (Status & LineStatus::DataReady) != 0;

        if ((PendingErrors_ & LineStatus::OverrunError) && (!Ready || !PreferData_))
        {
            PendingErrors_ &= ~LineStatus::OverrunError;
            PreferData_ = Ready;

            return std::unexpected
            {
                Error::OverrunError
            };
        }

        PreferData_ = false;
        const auto Errors = PendingErrors_ & CharacterErrors;
        PendingErrors_ &= LineStatus::OverrunError;

        if (Errors != 0)
        {
            if (Ready)
            {
                std::ignore = ReadRegister(
                    ReceiverBufferRegister
                );
            }

            if (Errors & LineStatus::BreakInterrupt)
            {
                return std::unexpected
                {
                    Error::BreakDetected
                };
            }

            if (Errors & LineStatus::FramingError)
            {
                return std::unexpected
                {
                    Error::FramingError
                };
            }

            return std::unexpected
            {
                Error::ParityError
            };
        }

        if (!Ready)
        {
            return std::unexpected
            {
                Error::WouldBlock
            };
        }

        return ReadRegister(
            ReceiverBufferRegister
        );
    }
}
