CXX ?= g++
CXXFLAGS ?= -std=c++20 -Wall -Wextra -Wpedantic
TARGET := ahegao-linux
SOURCE := ahegao/ahegao/ソース.cpp
INCLUDES := -Iahegao/ahegao/json-develop/include

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCE)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $(SOURCE) -o $(TARGET)

clean:
	rm -f $(TARGET)
