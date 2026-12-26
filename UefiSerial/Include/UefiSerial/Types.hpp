#pragma once

#include <cstdint>

namespace UefiSerial
{
	enum class Port : std::uint8_t
	{
		COM1 = 1,
		COM2,
		COM3,
		COM4
	};

	enum class BaudRate : std::uint32_t
	{
		Baud300 = 300,
		Baud600 = 600,
		Baud1200 = 1200,
		Baud2400 = 2400,
		Baud4800 = 4800,
		Baud9600 = 9600,
		Baud19200 = 19200,
		Baud38400 = 38400,
		Baud57600 = 57600,
		Baud115200 = 115200
	};

	enum class DataBits : std::uint8_t
	{
		Five = 5,
		Six,
		Seven,
		Eight
	};

	enum class Parity : std::uint8_t
	{
		None,
		Odd,
		Even,
		Mark,
		Space
	};

	enum class StopBits : std::uint8_t
	{
		One,
		OneAndHalf,
		Two
	};

	enum class FlowControl : std::uint8_t
	{
		None,
		RtsCts
	};
}
