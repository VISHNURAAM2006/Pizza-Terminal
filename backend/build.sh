#!/bin/bash
# Compile server.c on Linux/Mac

echo "Attempting to compile server.c..."

# Try to compile with gcc
gcc server.c -o server -lpthread

if [ -f server ]; then
    echo "Build successful! Created server binary"
    echo "Run with: ./server"
    exit 0
else
    echo ""
    echo "ERROR: Compilation failed!"
    echo ""
    echo "Please ensure you have the build essentials installed:"
    echo "  - Ubuntu/Debian: sudo apt-get install build-essential"
    echo "  - Mac: xcode-select --install"
    echo ""
    exit 1
fi
