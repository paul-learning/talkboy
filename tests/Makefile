CXXFLAGS = -std=c++17 -O1 -g -Wall -Wextra -Wno-unused-function -Werror -fsanitize=address,undefined -fno-sanitize-recover=all

test: build/test_talkboy
	./build/test_talkboy

build/test_talkboy: test_talkboy.cpp $(wildcard ../talkboy/*.h)
	mkdir -p build
	$(CXX) $(CXXFLAGS) $< -o $@

clean:
	rm -rf build

.PHONY: test clean
