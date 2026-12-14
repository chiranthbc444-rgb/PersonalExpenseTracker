# Personal Expense Tracker — C++ Web Application
# ------------------------------------------------
# Build:  make           (or: mingw32-make)
# Run:    make run       (or: ./server.exe)
# Clean:  make clean

CXX      = g++
CC       = gcc
CXXFLAGS = -std=c++17 -O2 -Wall
CFLAGS   = -O2
LDFLAGS  = -lws2_32

TARGET   = server.exe

.PHONY: all run clean

all: $(TARGET)

sqlite3.o: sqlite3.c sqlite3.h
	$(CC) $(CFLAGS) -c -o sqlite3.o sqlite3.c

$(TARGET): server.cpp sqlite3.o httplib.h sqlite3.h
	$(CXX) $(CXXFLAGS) -o $(TARGET) server.cpp sqlite3.o $(LDFLAGS)

run: $(TARGET)
	./$(TARGET)

clean:
	del /Q $(TARGET) sqlite3.o 2>nul || true
