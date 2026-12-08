CXX ?= g++
CXXFLAGS ?= -std=c++20 -Wall -Wextra -Wpedantic
TARGET := ahegao-linux
SOURCE := ahegao/ahegao/ソース.cpp
INCLUDES := -Iahegao/ahegao/json-develop/include
RELEASE_ARCHIVE := release.tar.gz
RELEASE_FILES := README.md Makefile initialize.sh $(TARGET) \
	ahegao/ahegao/ソース.cpp \
	ahegao/ahegao/json-develop/include \
	ahegao/toplayvoice/profiles \
	cangeGUI/GUImakejsonprofile/makeprofile.html

.PHONY: all clean release FORCE

all: $(TARGET)

$(TARGET): $(SOURCE)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $(SOURCE) -o $(TARGET)

release: $(RELEASE_ARCHIVE)

$(RELEASE_ARCHIVE): FORCE $(TARGET)
	tar -czf $@ --transform='s,^,release/,' $(RELEASE_FILES)

FORCE:

clean:
	rm -f $(TARGET)
