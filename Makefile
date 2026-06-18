CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -Iinclude
LDFLAGS = -lglfw3 -lgdi32 -lopengl32 -lglew32

SRC_DIR = src
OBJ_DIR = obj
BIN_DIR = build

# Find all source files
SOURCES = main.cpp $(SRC_DIR)/glad.c
OBJECTS = $(addprefix $(OBJ_DIR)/, $(notdir $(SOURCES:.cpp=.o)))
OBJECTS := $(OBJECTS:.c=.o)

# Create directories
$(shell mkdir -p $(OBJ_DIR) $(BIN_DIR))

# Default target
all: $(BIN_DIR)/SpaceShooter.exe

# Link object files into executable
$(BIN_DIR)/SpaceShooter.exe: $(OBJECTS)
	$(CXX) $^ -o $@ $(LDFLAGS)

# Compile C++ files
$(OBJ_DIR)/%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Compile C files (glad.c)
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Clean build files
clean:
	rm -rf $(OBJ_DIR) $(BIN_DIR)

# Run the game
run: $(BIN_DIR)/SpaceShooter.exe
	./$(BIN_DIR)/SpaceShooter.exe

.PHONY: all clean run