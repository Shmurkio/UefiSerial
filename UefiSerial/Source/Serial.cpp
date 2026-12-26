#include <UefiSerial/Serial.hpp>

#include <algorithm>
#include <chrono>
#include <immintrin.h>
#include <utility>

namespace UefiSerial
{
	auto Serial::Open(
		const Config& Settings
	) noexcept -> Result<Serial>
	{
		return Detail::Uart::Open(Settings).transform(
			[Editing = Settings.LineEditing](Detail::Uart&& Device)
			{
				return Serial
				{
					std::move(Device),
					Editing
				};
			}
		);
	}

	auto Serial::Send(
		std::span<const std::byte> Data
	) const noexcept -> WriteResult
	{
		const auto Sent = Device_.Write(
			Data
		);

		if (!Sent)
		{
			return std::unexpected
			{
				WriteError
				{
					Sent.error()
				}
			};
		}

		if (*Sent != Data.size())
		{
			return std::unexpected
			{
				WriteError
				{
					Error::ShortWrite,
					*Sent
				}
			};
		}

		return *Sent;
	}

	auto Serial::TryRead() const noexcept -> Result<std::uint8_t>
	{
		auto Value = Pending_
			? *std::exchange(Pending_, std::nullopt)
			: Device_.TryRead();

		if (
			Value != std::unexpected{ Error::WouldBlock } &&
			std::exchange(SkipLF_, false) &&
			Value == '\n'
		)
		{
			Value = Device_.TryRead();
		}

		if (Value == '\r' || Value == '\n')
		{
			PartialLine_ = false;
		}

		return Value;
	}

	auto Serial::CanRead() const noexcept -> bool
	{
		if (Pending_)
		{
			return true;
		}

		if (!SkipLF_)
		{
			return Device_.CanRead();
		}

		const auto Next = TryRead();

		if (Next == std::unexpected{ Error::WouldBlock })
		{
			return false;
		}

		Pending_ = Next;

		return true;
	}

	auto Serial::ReadByte() const noexcept -> Result<std::uint8_t>
	{
		if (!Pending_ && !SkipLF_ && !PartialLine_)
		{
			return Device_.ReadByte();
		}

		std::uint8_t Value{};

		return ReadExact(std::span{ &Value, 1 }).transform(
			[&](auto)
			{
				return Value;
			}
		).transform_error(
			[](ReadError Failure)
			{
				return Failure.Reason;
			}
		);
	}

	auto Serial::ReadSome(
		std::span<std::byte> Buffer
	) const noexcept -> Result<std::size_t>
	{
		if (Buffer.empty())
		{
			return 0;
		}

		const auto First = ReadByte();

		if (!First)
		{
			return std::unexpected
			{
				First.error()
			};
		}

		Buffer.front() = std::byte{ *First };

		std::size_t Count{ 1 };

		while (Count < Buffer.size())
		{
			const auto Next = TryRead();

			if (!Next)
			{
				if (Next.error() != Error::WouldBlock)
				{
					Pending_ = Next;
				}

				break;
			}

			Buffer[Count++] = std::byte{ *Next };
		}

		return Count;
	}

	auto Serial::Receive(
		std::span<std::byte> Buffer,
		Mode Kind,
		std::byte Delimiter
	) const noexcept -> ReadResult<std::size_t>
	{
		using Clock = std::chrono::steady_clock;

		if (Kind == Mode::Exact && Buffer.empty())
		{
			return 0;
		}

		const auto Timeout = Device_.ReadTimeout();
		const bool Timed = Timeout != 0ms;
		const auto Start = Timed ? Clock::now() : Clock::time_point{};

		const bool IsLine = Kind == Mode::Line || Kind == Mode::DiscardLine;

		bool Skipping = Kind == Mode::Line && PartialLine_;

		std::size_t Count{};
		std::size_t Attempts{};

		const auto Fail = [&](Error Reason)
		{
			const auto Kept = Kind == Mode::Line
				? std::min(Count, Buffer.size())
				: Count;

			return std::unexpected
			{
				ReadError
				{
					Reason,
					Kept
				}
			};
		};

		do
		{
			if (!Timed && IsLine && Attempts++ == Buffer.size() + 4096)
			{
				return Fail(Error::WouldBlock);
			}

			const auto Next = TryRead();

			if (!Next)
			{
				const auto Reason = Next.error();

				if (Timed && Reason == Error::WouldBlock)
				{
					_mm_pause();
					continue;
				}

				const bool DataLost =
					Reason == Error::ParityError ||
					Reason == Error::FramingError ||
					Reason == Error::OverrunError ||
					Reason == Error::BreakDetected;

				if (IsLine && DataLost)
				{
					PartialLine_ = true;
				}

				return Fail(
					Reason
				);
			}

			const auto Value = *Next;

			if (IsLine)
			{
				if (Value == '\r' || Value == '\n')
				{
					SkipLF_ = Value == '\r';

					if (Skipping)
					{
						Skipping = false;
						continue;
					}

					if (Kind == Mode::Line && Count > Buffer.size())
					{
						return Fail(
							Error::BufferOverflow
						);
					}

					return Count;
				}

				PartialLine_ = true;

				if (Skipping)
				{
					continue;
				}

				if (Kind == Mode::Line && LineEditing_)
				{
					if (Value == '\b' || Value == 0x7F)
					{
						if (Count != 0)
						{
							--Count;
						}

						continue;
					}

					if (Value == 0x15)
					{
						Count = 0;
						continue;
					}
				}
			}
			else if (Kind == Mode::Until && std::byte{ Value } == Delimiter)
			{
				return Count;
			}

			if (Count < Buffer.size())
			{
				Buffer[Count] = std::byte{ Value };
			}
			else if (Kind == Mode::Until)
			{
				Pending_ = Next;

				return Fail(
					Error::BufferOverflow
				);
			}

			++Count;

			if (Kind == Mode::Exact && Count == Buffer.size())
			{
				return Count;
			}
		}
		while (
			!Timed ||
			std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - Start) < Timeout
		);

		return Fail(
			Error::Timeout
		);
	}

	auto Serial::DiscardInput(
		std::size_t Limit
	) const noexcept -> ReadResult<std::size_t>
	{
		std::size_t Count{};

		while (Count < Limit)
		{
			const auto Next = TryRead();

			if (Next == std::unexpected{ Error::WouldBlock })
			{
				break;
			}

			if (!Next)
			{
				return std::unexpected
				{
					ReadError
					{
						Next.error(),
						Count
					}
				};
			}

			++Count;
		}

		return Count;
	}
}
