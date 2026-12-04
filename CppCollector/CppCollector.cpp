#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <pdh.h>
#include <iostream>
#include <string>
#include <thread>
#include <atomic>
#include <chrono>
#include <cstdio>
#include "RingBuffer.hpp"

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "pdh.lib")

struct TelemetrySample {
    long long timestamp;
    double cpuPercent;
    double ramPercent;
    double diskQueue;
    int intervalMs;
};

class HardwareMonitor {
private:
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER cpuCounter = nullptr;
    PDH_HCOUNTER diskCounter = nullptr;

public:
    HardwareMonitor() {
        PdhOpenQuery(nullptr, 0, &query);
        PdhAddEnglishCounterA(query, "\\Processor(_Total)\\% Processor Time", 0, &cpuCounter);
        PdhAddEnglishCounterA(query, "\\PhysicalDisk(_Total)\\Current Disk Queue Length", 0, &diskCounter);
        PdhCollectQueryData(query);
    }

    ~HardwareMonitor() {
        if (query) PdhCloseQuery(query);
    }

    TelemetrySample sample(int currentIntervalMs) {
        PDH_FMT_COUNTERVALUE cpuVal{}, diskVal{};
        PdhCollectQueryData(query);

        double cpu = 0.0;
        if (PdhGetFormattedCounterValue(cpuCounter, PDH_FMT_DOUBLE, nullptr, &cpuVal) == ERROR_SUCCESS) {
            cpu = cpuVal.doubleValue;
        }

        double disk = 0.0;
        if (PdhGetFormattedCounterValue(diskCounter, PDH_FMT_DOUBLE, nullptr, &diskVal) == ERROR_SUCCESS) {
            disk = diskVal.doubleValue;
        }

        double ram = 0.0;
        MEMORYSTATUSEX memInfo{};
        memInfo.dwLength = sizeof(MEMORYSTATUSEX);
        if (GlobalMemoryStatusEx(&memInfo)) {
            ram = static_cast<double>(memInfo.dwMemoryLoad);
        }

        auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();

        return TelemetrySample{ now, cpu, ram, disk, currentIntervalMs };
    }
};

// Thread 1: Hardware Producer
void producerLoop(RingBuffer<TelemetrySample, 256>& ringBuffer, std::atomic<int>& pollIntervalMs, std::atomic<bool>& running) {
    HardwareMonitor monitor;
    std::this_thread::sleep_for(std::chrono::seconds(1)); // Baseline PDH warmup

    while (running) {
        int interval = pollIntervalMs.load();
        TelemetrySample data = monitor.sample(interval);
        ringBuffer.push(data);
        std::this_thread::sleep_for(std::chrono::milliseconds(interval));
    }
}

// Thread 2: Remote Control Listener (Port 9001)
void commandListenerLoop(std::atomic<int>& pollIntervalMs, std::atomic<bool>& running) {
    SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSock == INVALID_SOCKET) return;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(9001);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (bind(listenSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        std::cerr << "[C++ CMD] Failed to bind control port 9001.\n";
        closesocket(listenSock);
        return;
    }

    listen(listenSock, 1);
    std::cout << "[C++ CMD] Listening for control commands on 127.0.0.1:9001...\n";

    while (running) {
        SOCKET clientSock = accept(listenSock, nullptr, nullptr);
        if (clientSock == INVALID_SOCKET) continue;

        char buf[128]{};
        int bytes = recv(clientSock, buf, sizeof(buf) - 1, 0);
        if (bytes > 0) {
            std::string cmd(buf, bytes);
            if (cmd.rfind("SET_INTERVAL:", 0) == 0) {
                try {
                    int newMs = std::stoi(cmd.substr(13));
                    if (newMs >= 100 && newMs <= 5000) {
                        pollIntervalMs.store(newMs);
                        std::cout << "[C++ CMD] Updated polling interval to " << newMs << "ms\n";
                    }
                }
                catch (...) {}
            }
        }
        closesocket(clientSock);
    }
    closesocket(listenSock);
}

int main() {
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "[ERROR] WSAStartup failed.\n";
        return 1;
    }

    RingBuffer<TelemetrySample, 256> ringBuffer;
    std::atomic<int> pollIntervalMs{ 1000 };
    std::atomic<bool> running{ true };

    std::thread producer(producerLoop, std::ref(ringBuffer), std::ref(pollIntervalMs), std::ref(running));
    std::thread cmdListener(commandListenerLoop, std::ref(pollIntervalMs), std::ref(running));

    std::cout << "[C++ AGENT] Multi-threaded collector started (Buffer Capacity: 256).\n";

    // Main Thread: Network Consumer / Streamer (Port 9000)
    while (running) {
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
            std::cout << "[C++ AGENT] Waiting for Python Engine on 127.0.0.1:9000...\n";
            closesocket(sock);
            std::this_thread::sleep_for(std::chrono::seconds(2));
            continue;
        }

        std::cout << "[C++ AGENT] Connected to Python Engine! Draining RingBuffer...\n";

        while (running) {
            auto sampleOpt = ringBuffer.pop();
            if (!sampleOpt.has_value()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            const auto& s = sampleOpt.value();
            char payload[256];
            snprintf(payload, sizeof(payload),
                "{\"timestamp\":%lld,\"cpu_percent\":%.2f,\"ram_percent\":%.2f,\"disk_queue\":%.2f,\"interval_ms\":%d}\n",
                s.timestamp, s.cpuPercent, s.ramPercent, s.diskQueue, s.intervalMs);

            int sent = send(sock, payload, static_cast<int>(strlen(payload)), 0);
            if (sent == SOCKET_ERROR) {
                std::cout << "[C++ AGENT] Stream disconnected. Buffering locally & reconnecting...\n";
                break;
            }

            std::cout << "[SENT | Buf:" << ringBuffer.size() << "] " << payload;
        }

        closesocket(sock);
    }

    running = false;
    producer.join();
    cmdListener.detach();
    WSACleanup();
    return 0;
}
