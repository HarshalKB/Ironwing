CXX      := g++
INC      := -Ithird_party/usr/include/SDL2 -Ithird_party/usr/include -Ithird_party/usr/include/x86_64-linux-gnu
CXXFLAGS := -std=c++17 -O2 -march=native -fno-math-errno -ffp-contract=off -pthread -D_REENTRANT -Wall -Wno-unused-function -Wno-sign-compare -Wno-misleading-indentation $(INC)
LIBS     := /usr/lib/x86_64-linux-gnu/libSDL2-2.0.so.0 /usr/lib/x86_64-linux-gnu/libGLEW.so.2.2 /usr/lib/x86_64-linux-gnu/libGL.so.1 -pthread
SRC      := $(wildcard src/*.cpp)
OBJ      := $(SRC:src/%.cpp=build/%.o)
HDR      := $(wildcard src/*.h)

all: flightsim

build/%.o: src/%.cpp $(HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c $< -o $@

flightsim: $(OBJ)
	$(CXX) $(OBJ) -o $@ $(LIBS)

# ---- Windows, cross-compiled on Linux (needs the g++-mingw-w64-x86-64-posix package)
WCXX     := x86_64-w64-mingw32-g++-posix
WFLAGS   := -std=c++17 -O2 -march=x86-64-v2 -fno-math-errno -ffp-contract=off -pthread -D__USE_MINGW_ANSI_STDIO=1 -DWIN32_LEAN_AND_MEAN -DNOMINMAX -D_WIN32_WINNT=0x0A00 \
            -DSDL_MAIN_HANDLED -DGLEW_STATIC -Isrc/win -Isrc -Ithird_party/usr/include/SDL2 -Ithird_party/usr/include
WOBJ     := $(SRC:src/%.cpp=build-win/%.o) build-win/glload.o

windows: build-win/IRONWING.exe

build-win/%.o: src/%.cpp $(HDR)
	@mkdir -p build-win
	$(WCXX) $(WFLAGS) -c $< -o $@
build-win/glload.o: src/win/glload.cpp
	@mkdir -p build-win
	$(WCXX) $(WFLAGS) -c $< -o $@
build-win/IRONWING.exe: $(WOBJ)
	$(WCXX) $(WOBJ) -o $@ -static -mwindows -s third_party/windows/SDL2.dll -lopengl32 -lws2_32 -liphlpapi

# ---- Linux copy for other computers (no instructions special to this processor)
POBJ     := $(SRC:src/%.cpp=build-portable/%.o)
portable: build-portable/flightsim
build-portable/%.o: src/%.cpp $(HDR)
	@mkdir -p build-portable
	$(CXX) $(CXXFLAGS:-march=native=-march=x86-64-v2) -include tools/oldlibm.h -c $< -o $@
build-portable/flightsim: $(POBJ)
	$(CXX) $(POBJ) -o $@ $(LIBS)

clean:
	rm -rf build build-win build-portable flightsim
.PHONY: all windows portable clean
