#!/bin/bash
# Compile Lab 3 (needs g++ with C++17 support)
set -e
g++ -O2 -std=c++17 -pthread -o lab3 lab3.cpp
echo "Build OK -> ./lab3"
