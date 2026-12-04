import asyncio
import json

async def handle_cpp_client(reader: asyncio.StreamReader, writer: asyncio.StreamWriter):
    addr = writer.get_extra_info('peername')
    print(f"[PYTHON ENGINE] C++ Agent connected from {addr}")

    try:
        while True:
            line = await reader.readline()
            if not line:
                break
            data = json.loads(line.decode('utf-8').strip())
            print(f"[RECEIVED] CPU: {data['cpu_percent']}% | RAM: {data['ram_percent']}% | TS: {data['timestamp']}")
    except Exception as e:
        print(f"[ERROR] Stream interrupted: {e}")
    finally:
        print("[PYTHON ENGINE] C++ Agent disconnected.")
        writer.close()
        await writer.wait_closed()

async def main():
    server = await asyncio.start_server(handle_cpp_client, '127.0.0.1', 9000)
    print("[PYTHON ENGINE] Listening for C++ telemetry on 127.0.0.1:9000...")
    async with server:
        await server.serve_forever()

if __name__ == "__main__":
    asyncio.run(main())
