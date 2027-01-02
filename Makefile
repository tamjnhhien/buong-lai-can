# CI chỉ gọi bốn lệnh này. Bên trong dùng ngôn ngữ gì là tùy trang.
.PHONY: setup check build clean wasm test-core
# Conan có thể đã cấu hình kho riêng trên máy; dùng thư mục riêng để ai chạy cũng giống nhau.
export CONAN_HOME := $(CURDIR)/build/conan-home
VENV := .venv
# emsdk để một thư mục tên cmake ngay trong PATH, make gọi thẳng sẽ báo Permission denied; để shell tìm giúp.
CMAKE := $(shell command -v cmake)
EMFLAGS := -std=c++20 -O3 -lembind -sMODULARIZE -sEXPORT_ES6 -sSINGLE_FILE -sENVIRONMENT=web,worker,node -sALLOW_MEMORY_GROWTH

setup:   ## cài thư viện
	python3 -m venv $(VENV)
	$(VENV)/bin/pip install -q conan
	$(VENV)/bin/conan profile detect --force
	$(VENV)/bin/conan install core -of build/conan --build=missing -s compiler.cppstd=20 -s build_type=Release

test-core:
	$(CMAKE) -S core -B build/tests -G Ninja -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/build/conan/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Release
	$(CMAKE) --build build/tests
	build/tests/core_tests

wasm: build/core.js
build/core.js: core/src/can_core.cpp core/src/can_core.hpp core/src/bindings.cpp core/js/core.js
	mkdir -p build
	em++ $(EMFLAGS) core/src/can_core.cpp core/src/bindings.cpp -o build/core-wasm.mjs
	cp core/js/core.js build/core.js

check: test-core wasm  ## lint và test
	node --test "core/**/*.test.mjs" "web/**/*.test.mjs"

build: clean wasm  ## xuất trang tĩnh vào dist/
	mkdir -p dist && cp -R web/. dist/ && find dist -name "*.test.mjs" -delete
	cp build/core.js build/core-wasm.mjs dist/
	mkdir -p dist/data && cp docs/design/cluster.dbc docs/design/trip.log dist/data/
clean:
	rm -rf dist
