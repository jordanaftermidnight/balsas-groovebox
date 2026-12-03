#!/bin/sh
# Mac tests of the pure logic.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
cc -std=c99 -Wall -Werror -o build/test_safety tests/test_safety.c
build/test_safety
c++ -std=c++17 -Wall -Werror -Iengine -o build/test_engine tests/test_engine.cpp
build/test_engine
