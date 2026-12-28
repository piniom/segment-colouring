CXXFLAGS = -O3 -march=native -std=c++17 -pthread

all: big climb retro_fast

%: %.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

clean:
	rm -f big climb retro_fast

.PHONY: all clean
