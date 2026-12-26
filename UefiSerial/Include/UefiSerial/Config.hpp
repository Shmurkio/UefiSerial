#pragma once

#include <UefiSerial/Types.hpp>

#include <chrono>

namespace UefiSerial
{
	using namespace std::chrono_literals;

	struct Config
	{
		UefiSerial::Port Port = Port::COM1;
		UefiSerial::BaudRate BaudRate = BaudRate::Baud115200;
		UefiSerial::DataBits DataBits = DataBits::Eight;
		UefiSerial::Parity Parity = Parity::None;
		UefiSerial::StopBits StopBits = StopBits::One;
		UefiSerial::FlowControl FlowControl = FlowControl::None;

		std::chrono::milliseconds ReadTimeout = 1000ms;
		std::chrono::milliseconds WriteTimeout = 1000ms;

		bool DiscardInputOnOpen = false;
		bool LineEditing = false;
	};
}
