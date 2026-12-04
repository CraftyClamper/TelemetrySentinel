#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <pdh.h>
#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <cstdio>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "pdh.lib")

class TelemetryCollector {
private:
    PDH_HQUERY cpuQuery = nullptr;
    PDH_HCOUNTER cpuTotal = nullptr;

public:
    TelemetryCollector() {
        PdhOpenQuery(nullptr, 0, &cpuQuery);
        PdhAddEnglishCounterA(cpuQuery, "\\Processor(_Total)\\% Processor Time", 0, &cpuTotal);
        PdhCollectQueryData(cpuQuery);
    }

    ~TelemetryCollector() {
        if (cpuQuery) PdhCloseQuery(cpuQuery);
    }

    double getCpuUsage() {
        PDH_FMT_COUNTERVALUE counterVal;
        PdhCollectQueryData(cpuQuery);
        if (PdhGetFormattedCounterValue(cpuTotal, PDH_FMT_DOUBLE, nullptr, &counterVal) == ERROR_SUCCESS) {
            return counterVal.doubleValue;
        }
        return 0.0;
    }

    double getRamUsage() {
        MEMORYSTATUSEX memInfo;
        memInfo.dwLength = sizeof(MEMORYSTATUSEX);
        if (GlobalMemoryStatusEx(&memInfo)) {
            return static_cast<double>(memInfo.dwMemoryLoad);
        }
        return 0.0;
    }
};

int main() {
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "[ERROR] WSAStartup failed.\n";
        return 1;
    }

    TelemetryCollector collector;
    std::cout << "[C++ AGENT] Initialized hardware counters. Connecting to Python Engine on 127.0.0.1:9000...\n";

    std::this_thread::sleep_for(std::chrono::seconds(1));

    while (true) {
        SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (sock == INVALID_SOCKET) {
            std::this_thread::sleep_for(std::chrono::seconds(2));
            continue;
        }

        sockaddr_in serverAddr{};
        serverAddr.sin_family = AF_INET;
        serverAddr.sin_port = htons(9000);
        inet_pton(AF_INET, "127.0.0.1", &serverAddr.sin_addr);

        if (connect(sock, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) == SOCKET_ERROR) {
            std::cout << "[C++ AGENT] Waiting for Python receiver on port 9000...\n";
            closesocket(sock);
            std::this_thread::sleep_for(std::chrono::seconds(2));
            continue;
        }

        std::cout << "[C++ AGENT] Connected! Streaming telemetry...\n";

        while (true) {
            double cpu = collector.getCpuUsage();
            double ram = collector.getRamUsage();
            auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();

            char payload[256];
            snprintf(payload, sizeof(payload),
                "{\"timestamp\":%lld,\"cpu_percent\":%.2f,\"ram_percent\":%.2f}\n",
                now, cpu, ram);

            int sent = send(sock, payload, static_cast<int>(strlen(payload)), 0);
            if (sent == SOCKET_ERROR) {
                std::cout << "[C++ AGENT] Connection lost. Reconnecting...\n";
                break;
            }

            std::cout << "[SENT] " << payload;
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        }

        closesocket(sock);
    }

    WSACleanup();
    return 0;
}
