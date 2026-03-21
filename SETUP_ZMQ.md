# ZeroMQ Setup for Unreal Autotune

## Windows (C++ side)

### Option A: vcpkg (recommended)
```cmd
git clone https://github.com/microsoft/vcpkg.git C:\vcpkg
cd C:\vcpkg
bootstrap-vcpkg.bat
vcpkg install zeromq:x64-windows cppzmq:x64-windows
```

Then update the `.jucer` header/library paths to:
- Header: `C:\vcpkg\installed\x64-windows\include`
- Library: `C:\vcpkg\installed\x64-windows\lib`
- External library: `libzmq-v143-mt-4_3_6.lib` (or whatever version vcpkg installs)

Copy `libzmq-v143-mt-4_3_6.dll` to the VST3 bundle's `Contents\x86_64-win\` folder.

### Option B: Manual download
1. Download libzmq from https://github.com/zeromq/libzmq/releases (Windows x64 build)
2. Download cppzmq from https://github.com/zeromq/cppzmq (header-only: just `zmq.hpp`)
3. Place both in `C:\Libraries\zmq\`:
   ```
   C:\Libraries\zmq\
   ├── include\
   │   ├── zmq.h
   │   ├── zmq.hpp
   │   └── zmq_addon.hpp
   └── lib\
       ├── libzmq-v143-mt-4_3_6.lib
       └── libzmq-v143-mt-4_3_6.dll
   ```
4. Copy the `.dll` to your VST3 output folder.

## Python (backend)
```cmd
cd backend
pip install -r requirements.txt
python backend_server.py
```

## Testing
1. Start the Python backend: `python backend/backend_server.py`
2. Build and install the plugin: `Build and Install.bat`
3. Open FL Studio, load Unreal Autotune on a vocal track
4. Play — you should hear the test distortion effect (proves IPC works)
5. Stop and replay the same section — should play from cache (0ms latency)
