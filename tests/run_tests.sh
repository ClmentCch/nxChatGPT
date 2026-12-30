#!/usr/bin/env bash
# Host unit tests for the portable core of nxChatGPT.
set -euo pipefail
cd "$(dirname "$0")/.."
CXX="${CXX:-g++}"
"$CXX" -std=c++17 -Wall -Wextra -I source \
    tests/test_core.cpp source/core/json.cpp source/core/core.cpp \
    -o tests/test_core
./tests/test_core
