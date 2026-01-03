// DivaProTest.cpp : This file contains the 'main' function. Program execution begins and ends there.
//

#include <iostream>
#include <windows.h>
#include <initguid.h>
#include <hidclass.h>
//#include <hidsdi.h>
#include <stdio.h>
#include <string>
#include <iostream>
#include <SetupAPI.h>
#include <initguid.h>
#include <usbiodef.h>
#include <windows.h>
#include <tlhelp32.h>
#include <iostream>
#include <vector>
#include <string>

// --- Standard Window Finding Boilerplate ---
DWORD GetProcessIdByName(const std::wstring& processName) {
	PROCESSENTRY32W entry;
	entry.dwSize = sizeof(PROCESSENTRY32W);
	HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, NULL);
	if (snapshot == INVALID_HANDLE_VALUE) return 0;
	if (Process32FirstW(snapshot, &entry)) {
		do {
			if (processName == entry.szExeFile) {
				CloseHandle(snapshot);
				return entry.th32ProcessID;
			}
		} while (Process32NextW(snapshot, &entry));
	}
	CloseHandle(snapshot);
	return 0;
}

struct EnumData { DWORD processId; HWND hWnd; };
BOOL CALLBACK EnumWindowsProc(HWND hWnd, LPARAM lParam) {
	EnumData* data = reinterpret_cast<EnumData*>(lParam);
	DWORD windowPid = 0;
	GetWindowThreadProcessId(hWnd, &windowPid);
	if (windowPid == data->processId && IsWindowVisible(hWnd) && GetConsoleWindow() != hWnd) {
		data->hWnd = hWnd;
		return FALSE;
	}
	return TRUE;
}
HWND FindMainWindow(DWORD processId) {
	EnumData data = { processId, NULL };
	EnumWindows(EnumWindowsProc, reinterpret_cast<LPARAM>(&data));
	return data.hWnd;
}

struct KeyController {
	WORD vkCode;
	WORD scanCode;
	bool wasPressed;

	// Constructor now takes an int (Virtual Key Code)
	// Example: VK_F20, VK_RETURN, VK_SPACE, 0x51 (Q)
	KeyController(int targetVkCode) {
		vkCode = static_cast<WORD>(targetVkCode);

		// We still map to Scan Code because games often ignore VK codes
		scanCode = MapVirtualKey(vkCode, MAPVK_VK_TO_VSC);

		wasPressed = false;
	}

	void Update(bool shouldBePressed) {
		// RISING EDGE: False -> True
		if (shouldBePressed && !wasPressed) {
			DWORD pid = GetProcessIdByName(L"diva.exe");
			if (pid == 0) {
				std::cout << "Process not found. Please start the application." << std::endl;
				return;
			}

			HWND hwnd = FindMainWindow(pid);
			if (!hwnd) {
				std::cout << "Window not found." << std::endl;
				return;
			}
			SetForegroundWindow(hwnd);
			Sleep(100);
			SendInternal(0);
			std::cout << "[Event] Key Down (VK: " << vkCode << ")" << std::endl;
			wasPressed = true;
		}
		// FALLING EDGE: True -> False
		else if (!shouldBePressed && wasPressed) {
			SendInternal(KEYEVENTF_KEYUP);
			std::cout << "[Event] Key Up (VK: " << vkCode << ")" << std::endl;
			wasPressed = false;
		}
	}

private:
	void SendInternal(DWORD flags) {
		INPUT input = { 0 };
		input.type = INPUT_KEYBOARD;
		input.ki.wVk = vkCode;
		input.ki.wScan = scanCode;
		input.ki.dwFlags = KEYEVENTF_SCANCODE | flags;
		SendInput(1, &input, sizeof(INPUT));
	}
};

HANDLE hDeviceHandle;
bool initialize()
	{
		HDEVINFO hDevInfo = SetupDiGetClassDevs(&GUID_DEVINTERFACE_HID, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
		if (hDevInfo == INVALID_HANDLE_VALUE)
		{
			printf("DivaPro::Initialize(): SetupDiGetClassDevs returned INVALID_HANDLE_VALUE\n");
			return false;
		}
		LPCWSTR devPath = NULL;
		for (size_t i = 0;; i++)
		{
			SP_DEVICE_INTERFACE_DATA device_interface_data = {0};
			device_interface_data.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);
			BOOL success = SetupDiEnumDeviceInterfaces(
					hDevInfo,
					NULL,
					&GUID_DEVINTERFACE_HID,
					(DWORD)i,
					&device_interface_data);
			if (!success)
			{
				printf("DivaPro SetupDiEnumDeviceInterfaces fail\n");
				break;
			}
			ULONG required_length = 0;
			success = SetupDiGetDeviceInterfaceDetail(
					hDevInfo,
					&device_interface_data,
					NULL,
					0,
					&required_length,
					NULL);

			UINT8 *interface_data = (UINT8 *)calloc(required_length, sizeof(UINT8));

			PSP_DEVICE_INTERFACE_DETAIL_DATA device_interface_detail_data = (PSP_DEVICE_INTERFACE_DETAIL_DATA)interface_data;
			device_interface_detail_data->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA);

			ULONG actual_length = required_length;
			success = SetupDiGetDeviceInterfaceDetail(
					hDevInfo,
					&device_interface_data,
					device_interface_detail_data,
					actual_length,
					&required_length,
					NULL);

			if (!success)
			{
				printf("DivaPro SetupDiGetDeviceInterfaceDetail fail\n");
				continue;
			}
			if (
					wcsstr(device_interface_detail_data->DevicePath, L"vid_1973") == 0 ||
					wcsstr(device_interface_detail_data->DevicePath, L"pid_8000") == 0)
			{
				printf("DivaPro::Initialize(): ignore devpath %ls\n", device_interface_detail_data->DevicePath);
				continue;
			}
			printf("DivaPro::Initialize(): devpath %ls\n", device_interface_detail_data->DevicePath);
			devPath = device_interface_detail_data->DevicePath;
			break;
		}
		if (devPath == NULL)
		{
			SetupDiDestroyDeviceInfoList(hDevInfo);
			return false;
		}
		printf("DivaPro::Initialize(): desc %ls\n", devPath);
		hDeviceHandle = CreateFile(
				devPath,
				GENERIC_READ | GENERIC_WRITE,
				FILE_SHARE_READ | FILE_SHARE_WRITE,
				NULL,
				OPEN_EXISTING,
				0,
				NULL);
		if (hDeviceHandle == INVALID_HANDLE_VALUE)
		{
			printf("DivaPro::Initialize(): Open device failed. %d\n", GetLastError());
			SetupDiDestroyDeviceInfoList(hDevInfo);
			return false;
		}

		//PHIDP_PREPARSED_DATA preparsedData;
		//if (!HidD_GetPreparsedData(hDeviceHandle, &preparsedData)) {
		//	std::cerr << "Failed to get preparsed data." << std::endl;
		//	return false;
		//}

		//HIDP_CAPS caps;
		//HidP_GetCaps(preparsedData, &caps);
		//HidD_FreePreparsedData(preparsedData);

		//// InputReportByteLength includes the Report ID byte
		//size_t bufferSize = caps.InputReportByteLength;

		//printf("[TLAC:DivaPro] buffersize %lld\n", bufferSize); // 8
		//return false;

		//if (!WinUsb_Initialize(hDeviceHandle, &hInterfaceHandle))
		//{
		//	printf("[TLAC] DivaPro::Initialize(): WinUsb_Initialize failed.\n");
		//	std::cout << GetLastError() << std::endl;
		//	SetupDiDestroyDeviceInfoList(hDevInfo);
		//	CloseHandle(hDeviceHandle);
		//	return false;
		//}

		//USB_INTERFACE_DESCRIPTOR USBInterfaceDescriptor;
		//if (!WinUsb_QueryInterfaceSettings(hInterfaceHandle, 0, &USBInterfaceDescriptor))
		//{
		//	std::cout << GetLastError() << std::endl;
		//	SetupDiDestroyDeviceInfoList(hDevInfo);
		//	CloseHandle(hDeviceHandle);
		//	return false;
		//}
		SetupDiDestroyDeviceInfoList(hDevInfo);
		return true;
	}

int main() {
	initialize();
	KeyController keyHelper(0x83); // F20

	uint8_t conState[8];
	while (true) {
		ULONG len = 0;
		memset(conState, 0, sizeof(conState));
		BOOL bResult = ReadFile(hDeviceHandle, conState, sizeof(conState), &len, nullptr);
		if (!bResult)
		{
			printf("DivaPro::PollInput(): ReadFile failed. %d\n", GetLastError());
			return 0;
		}
		bool pressed = (conState[3] >> 0) & 1;
		keyHelper.Update(pressed);

		Sleep(20);
	}

	return 0;
}

// Run program: Ctrl + F5 or Debug > Start Without Debugging menu
// Debug program: F5 or Debug > Start Debugging menu

// Tips for Getting Started: 
//   1. Use the Solution Explorer window to add/manage files
//   2. Use the Team Explorer window to connect to source control
//   3. Use the Output window to see build output and other messages
//   4. Use the Error List window to view errors
//   5. Go to Project > Add New Item to create new code files, or Project > Add Existing Item to add existing code files to the project
//   6. In the future, to open this project again, go to File > Open > Project and select the .sln file
