CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Werror

test: tests probe_tests
	./tests
	./probe_tests

tests: tests.cpp bridge.cpp bridge.hpp
	$(CXX) $(CXXFLAGS) -o tests tests.cpp bridge.cpp

probe_tests: probe_tests.cpp probe.cpp probe.hpp
	$(CXX) $(CXXFLAGS) -o probe_tests probe_tests.cpp probe.cpp

# The probe core is also built as plain C++11 for the pack.
probe_c11: probe.cpp probe.hpp
	$(CXX) -std=c++11 -O2 -Wall -Wextra -Werror -c probe.cpp -o probe_c11.o

clean:
	rm -f tests probe_tests probe_c11.o

.PHONY: test clean
