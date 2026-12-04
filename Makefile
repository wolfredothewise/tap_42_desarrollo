CC          = gcc
CXX         = g++
CFLAGS      = -Wall -Wextra -Werror -g -MMD -MP -Iserver/include \
              -Iserver/lib/cjson
CJSON_FLAGS = -Wall -Wextra -g -Iserver/lib/cjson
CXXFLAGS    = -std=c++17 -Wall -Wextra -Werror -g -fPIC -MMD -MP \
              -Igui_client/src

SERVER_BIN  = server_bin
CLI_BIN     = cli_bin
GUI_BIN     = gui_bin
SMOKE_BIN   = gui_smoke

SERVER_SRCS = $(wildcard server/src/*.c)
SERVER_OBJS = $(SERVER_SRCS:.c=.o)

CJSON_SRC   = server/lib/cjson/cJSON.c
CJSON_OBJ   = $(CJSON_SRC:.c=.o)

CLI_SRCS    = $(wildcard cli_client/*.c)
CLI_OBJS    = $(CLI_SRCS:.c=.o)

GUI_DIR     = gui_client
GUI_BUILD   = $(GUI_DIR)/build
GUI_SRCS    = $(filter-out $(GUI_DIR)/src/main.cpp,\
              $(wildcard $(GUI_DIR)/src/*.cpp))
GUI_MOC_HDR = $(GUI_DIR)/src/mainwindow.hpp $(GUI_DIR)/src/connection.hpp
GUI_MOC_SRC = $(patsubst $(GUI_DIR)/src/%.hpp,$(GUI_BUILD)/moc_%.cpp,\
              $(GUI_MOC_HDR))
GUI_OBJS    = $(patsubst $(GUI_DIR)/src/%.cpp,$(GUI_BUILD)/%.o,$(GUI_SRCS)) \
              $(GUI_MOC_SRC:.cpp=.o)
GUI_MAIN    = $(GUI_BUILD)/main.o
SMOKE_OBJ   = $(GUI_BUILD)/gui_smoke.o

WORLD_FILE  = data/world.json
PORT        = 4242
TEST_PORT   = 4399

HAVE_QT := $(shell pkg-config --exists Qt6Widgets Qt6Network && echo yes)
ifeq ($(HAVE_QT),yes)
QT_CFLAGS := $(shell pkg-config --cflags Qt6Widgets Qt6Network)
QT_LIBS   := $(shell pkg-config --libs Qt6Widgets Qt6Network)
MOC_DIR   := $(shell pkg-config --variable=libexecdir Qt6Core)
MOC       := $(or $(wildcard $(MOC_DIR)/moc),$(shell command -v moc-qt6),\
             $(shell command -v moc))
endif

ifeq ($(HAVE_QT),yes)
all: $(SERVER_BIN) $(CLI_BIN) $(GUI_BIN)
else
all: $(SERVER_BIN) $(CLI_BIN)
	@echo "Note: Qt6 not found, GUI not built. Run 'make install'."
endif

$(SERVER_BIN): $(SERVER_OBJS) $(CJSON_OBJ)
	$(CC) $(CFLAGS) -o $@ $^

$(CLI_BIN): $(CLI_OBJS) $(CJSON_OBJ)
	$(CC) $(CFLAGS) -o $@ $^

$(GUI_BIN): $(GUI_OBJS) $(GUI_MAIN)
	@test "$(HAVE_QT)" = yes || { echo "Qt6 missing: make install"; exit 1; }
	$(CXX) $(CXXFLAGS) -o $@ $^ $(QT_LIBS)

$(SMOKE_BIN): $(GUI_OBJS) $(SMOKE_OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(QT_LIBS)

server/src/%.o: server/src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

$(CJSON_OBJ): $(CJSON_SRC)
	$(CC) $(CJSON_FLAGS) -c $< -o $@

cli_client/%.o: cli_client/%.c
	$(CC) $(CFLAGS) -Icli_client -c $< -o $@

$(GUI_BUILD):
	mkdir -p $@

$(GUI_BUILD)/moc_%.cpp: $(GUI_DIR)/src/%.hpp | $(GUI_BUILD)
	$(MOC) $< -o $@

$(GUI_BUILD)/%.o: $(GUI_BUILD)/%.cpp
	$(CXX) $(CXXFLAGS) $(QT_CFLAGS) -c $< -o $@

$(GUI_BUILD)/%.o: $(GUI_DIR)/src/%.cpp | $(GUI_BUILD)
	$(CXX) $(CXXFLAGS) $(QT_CFLAGS) -c $< -o $@

$(SMOKE_OBJ): $(GUI_DIR)/tests/gui_smoke.cpp | $(GUI_BUILD)
	$(CXX) $(CXXFLAGS) $(QT_CFLAGS) -c $< -o $@

install:
	@which gcc g++ make pkg-config > /dev/null || \
		{ echo "Error: gcc, g++, make and pkg-config are required"; exit 1; }
	@which cppcheck > /dev/null || echo "Warning: install cppcheck (lint)"
	@if pkg-config --exists Qt6Widgets Qt6Network; then \
		echo "Qt6 found: GUI can be built."; \
	elif [ "$$(id -u)" = 0 ] && which apt-get > /dev/null; then \
		apt-get install -y qt6-base-dev cppcheck; \
	else \
		echo "Qt6 not found. Install it with one of:"; \
		echo "  sudo apt-get install qt6-base-dev"; \
		echo "  conda install -c conda-forge qt6-main   (no root needed)"; \
		echo "  brew install qt                          (macOS/Linuxbrew)"; \
	fi

run-server: $(SERVER_BIN)
	./$(SERVER_BIN) $(WORLD_FILE) $(PORT)

run-client: $(CLI_BIN)
	./$(CLI_BIN)

run-client-gui: $(GUI_BIN)
	./$(GUI_BIN)

lint:
	@which cppcheck > /dev/null || \
		{ echo "cppcheck not installed: make install"; exit 1; }
	cppcheck --enable=warning,style,performance,portability --check-level=exhaustive \
		--suppress=missingIncludeSystem --suppress=constParameterPointer \
		--suppress=constVariablePointer --suppress=constParameter \
		--suppress=unusedFunction --suppress=variableScope --inline-suppr \
		--error-exitcode=1 -Iserver/include -Iserver/lib/cjson \
		-Icli_client server/src cli_client
	cppcheck --language=c++ --std=c++17 \
		--enable=warning,style,performance,portability \
		--suppress=missingIncludeSystem --suppress=constParameterPointer \
		--suppress=constVariablePointer --suppress=constParameter \
		--suppress=unusedFunction --suppress=variableScope \
		--suppress=unknownMacro --suppress=useStlAlgorithm --error-exitcode=1 \
		$(GUI_DIR)/src $(GUI_DIR)/tests

test: $(SERVER_BIN)
	@./$(SERVER_BIN) $(WORLD_FILE) $(TEST_PORT) > /dev/null 2>&1 & \
	pid=$$!; sleep 1; bash tests/smoke.sh $(TEST_PORT); status=$$?; \
	kill $$pid; exit $$status

test-gui: $(SERVER_BIN) $(SMOKE_BIN)
	@./$(SERVER_BIN) $(WORLD_FILE) $(TEST_PORT) > /dev/null 2>&1 & \
	pid=$$!; sleep 1; \
	QT_QPA_PLATFORM=offscreen ./$(SMOKE_BIN) $(TEST_PORT); status=$$?; \
	kill $$pid; exit $$status

clean:
	rm -f $(SERVER_OBJS) $(CJSON_OBJ) $(CLI_OBJS) $(SERVER_OBJS:.o=.d) \
		$(CLI_OBJS:.o=.d) $(SERVER_BIN) $(CLI_BIN) $(GUI_BIN) $(SMOKE_BIN)
	rm -rf $(GUI_BUILD)

re: clean all

-include $(SERVER_OBJS:.o=.d) $(CLI_OBJS:.o=.d)
-include $(wildcard $(GUI_BUILD)/*.d)

.PHONY: all install run-server run-client run-client-gui lint test \
	test-gui clean re
