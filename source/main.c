name: Build 3DS Homebrew

on:
  push:
    branches: [ main, master ]
  workflow_dispatch:

permissions:
  contents: write

jobs:
  build:
    runs-on: ubuntu-latest
    container:
      image: devkitpro/devkitarm:latest
    steps:
      - uses: actions/checkout@v4

      - name: Build bannertool and makerom
        run: |
          apt-get update && apt-get install -y cmake git build-essential python3
          GH="https://""github.com"
          git clone --depth 1 --branch 1.2.3 "$GH/carstene1ns/3ds-bannertool.git" /tmp/bt
          cmake -S /tmp/bt -B /tmp/bt/build -DCMAKE_CXX_FLAGS="-include cstdint"
          cmake --build /tmp/bt/build -j && cp /tmp/bt/build/bannertool /opt/devkitpro/tools/bin/
          git clone --depth 1 --branch makerom-v0.19.0 "$GH/3DSGuy/Project_CTR.git" /tmp/ctr
          make -C /tmp/ctr/makerom deps -j && make -C /tmp/ctr/makerom -j
          cp /tmp/ctr/makerom/bin/makerom /opt/devkitpro/tools/bin/

      - name: Compile CIA
        run: |
          export PATH="/opt/devkitpro/tools/bin:$PATH"
          rm -f LumaHelper.cia LumaHelper.3dsx LumaHelper.elf build.rsf assets/banner.png assets/icon.png assets/audio.wav
          make clean || true
          make -j
          mkdir -p build assets
          ELF_FILE=$(find . -maxdepth 1 -name '*.elf' | head -n 1)
          test -n "$ELF_FILE"
          python3 -c 'import struct,zlib,wave; mk=lambda p,w,h:open(p,"wb").write(b"\x89PNG\r\n\x1a\n"+(lambda t,d:struct.pack(">I",len(d))+t+d+struct.pack(">I",zlib.crc32(t+d)&0xffffffff))(b"IHDR",struct.pack(">IIBBBBB",w,h,8,2,0,0,0))+(lambda t,d:struct.pack(">I",len(d))+t+d+struct.pack(">I",zlib.crc32(t+d)&0xffffffff))(b"IDAT",zlib.compress(b"".join(b"\x00"+b"\x1e\x90\xff"*w for _ in range(h))))+b"\x00\x00\x00\x00IEND\xaeB`\x82"); mk("assets/banner.png",256,128); mk("assets/icon.png",48,48); wf=wave.open("assets/audio.wav","wb"); wf.setnchannels(1); wf.setsampwidth(2); wf.setframerate(22050); wf.writeframes(b"\x00\x00"*11025); wf.close()'
          printf '%s\n' \
            'BasicInfo:' \
            '  Title: "LumaHelper"' \
            '  CompanyCode: "00"' \
            '  ProductCode: "CTR-H-LMHP"' \
            '  ContentType: Application' \
            '  Logo: Homebrew' \
            'TitleInfo:' \
            '  UniqueId: 0x0FF398' \
            '  Category: Application' \
            'Option:' \
            '  UseOnSD: true' \
            '  FreeProductCode: true' \
            '  MediaFootPadding: false' \
            '  EnableCrypt: false' \
            'AccessControlInfo:' \
            '  CoreVersion: 2' \
            '  DescVersion: 2' \
            '  ReleaseKernelMajor: "02"' \
            '  ReleaseKernelMinor: "33"' \
            '  ExtSaveDataId: 0x0FF398' \
            '  HandleTableSize: 0x200' \
            '  IdealProcessor: 0' \
            '  AffinityMask: 1' \
            '  Priority: 48' \
            '  MaxCpu: 0' \
            '  SystemMode: 64MB' \
            '  SystemModeExt: Legacy' \
            '  CpuSpeed: 268MHz' \
            '  EnableL2Cache: false' \
            '  MemoryType: Application' \
            '  SystemCallAccess:' \
            '    ControlMemory: 1' \
            '    QueryMemory: 2' \
            '    ExitProcess: 3' \
            '    CreateThread: 8' \
            '    ExitThread: 9' \
            '    SleepThread: 10' \
            '    CreateMutex: 19' \
            '    ReleaseMutex: 20' \
            '    CreateSemaphore: 21' \
            '    ReleaseSemaphore: 22' \
            '    CreateEvent: 23' \
            '    SignalEvent: 24' \
            '    ClearEvent: 25' \
            '    CreateMemoryBlock: 30' \
            '    MapMemoryBlock: 31' \
            '    UnmapMemoryBlock: 32' \
            '    CloseHandle: 35' \
            '    WaitSynchronization1: 36' \
            '    WaitSynchronizationN: 37' \
            '    ArbitrateAddress: 38' \
            '    DuplicateHandle: 39' \
            '    GetSystemTick: 40' \
            '    GetProcessInfo: 43' \
            '    GetThreadInfo: 44' \
            '    ConnectToPort: 45' \
            '    SendSyncRequest: 50' \
            '    OpenProcess: 51' \
            '    GetProcessId: 53' \
            '    GetThreadId: 55' \
            '    OutputDebugString: 61' \
            '  InterruptNumbers:' \
            '  FileSystemAccess:' \
            '    - DirectSdmc' \
            '  ServiceAccessControl:' \
            '    - am:net' \
            '    - am:u' \
            '    - cfg:u' \
            '    - fs:USER' \
            '    - gsp::Gpu' \
            '    - hid:USER' \
            '    - apt:U' \
            'SystemControlInfo:' \
            '  SaveDataSize: 0KB' \
            '  RemasterVersion: 0' \
            '  StackSize: 0x00040000' \
            '  JumpId: 0x000400000FF39800' > build.rsf
          bannertool makebanner -i assets/banner.png -a assets/audio.wav -o build/banner.bnr
          bannertool makesmdh -s "Luma Helper" -l "EUR Game Tips & Scanner" -p "Homebrew" -i assets/icon.png -o build/icon.smdh
          makerom -f cia -o LumaHelper.cia -elf "$ELF_FILE" -rsf build.rsf -banner build/banner.bnr -icon build/icon.smdh
          test -f LumaHelper.cia

      - uses: softprops/action-gh-release@v2
        with:
          tag_name: latest
          name: Latest Build
          files: LumaHelper.cia
