CXX = g++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra

er_sim: main.cpp data_structures.hpp models.hpp simulator.hpp
	$(CXX) $(CXXFLAGS) -o er_sim main.cpp

clean:
	rm -f er_sim er_sim.exe
