CXXFLAGS = -std=c++17 -O2 -Wall -Wextra
HEADERS = src/isa.hpp src/machine.hpp src/functional.hpp src/pipeline.hpp

rvsim: src/main.cpp $(HEADERS)
	$(CXX) $(CXXFLAGS) src/main.cpp -o $@

test: tests/test.cpp $(HEADERS)
	$(CXX) $(CXXFLAGS) -UNDEBUG tests/test.cpp -o rvtests && ./rvtests

clean:
	rm -f rvsim rvtests
