#include <VsEdk2.h>
#include <UefiSerial/UefiSerial.hpp>

#include <chrono>

EFI_STATUS EFIAPI UefiMain(
	[[maybe_unused]] EFI_HANDLE ImageHandle,
	[[maybe_unused]] EFI_SYSTEM_TABLE* SystemTable
)
{
	using namespace std::chrono_literals;

	auto Device = UefiSerial::Serial::Open(
		{
			.ReadTimeout = 30s,
			.DiscardInputOnOpen = true,
			.LineEditing = true
		}
	);

	if (!Device)
	{
		return EFI_DEVICE_ERROR;
	}

	std::ignore = Device->Print(
		"Enter a number: "
	);

	std::ignore = Device->Flush();

	const auto Number = Device->ReadAs<int>();

	if (!Number)
	{
		return Number.error().Reason == UefiSerial::Error::Timeout ? EFI_TIMEOUT : EFI_DEVICE_ERROR;
	}

	std::ignore = Device->Println(
		"Received {}",
		*Number
	);

	std::ignore = Device->Flush();

	return EFI_SUCCESS;
}
