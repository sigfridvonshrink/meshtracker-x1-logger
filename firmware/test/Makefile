# Copyright 2026 sigfridvonshrink
# SPDX-License-Identifier: Apache-2.0
# `make -C firmware/test`: the core's tests, then a made-up drive read back by mtools.
OUT := $(or $(TMPDIR),/tmp)/x1-logger-test
CORE := $(wildcard ../src/core/*.cpp ../src/core/*.h)
TESTS := $(wildcard test_*.cpp)

# the core's tests in this many processes beside each other
PARTS := 8

test: $(OUT)/core
	seq 0 $$(($(PARTS) - 1)) | xargs -P $(PARTS) -I{} $(OUT)/core $(OUT)/drive.img {} $(PARTS)
	/sbin/fsck.fat -n $(OUT)/drive.img
	python3 test_readback.py $(OUT)/drive.img
	python3 test_baro.py $(OUT)/coef.txt

$(OUT)/core: $(TESTS) test_common.h $(CORE)
	mkdir -p $(OUT)
	g++ -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Werror -o $@ $(TESTS) $(filter %.cpp,$(CORE))

.PHONY: test
