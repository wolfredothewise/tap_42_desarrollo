# -----------------------------------------------------------------------------
# Colores y helpers de salida
# -----------------------------------------------------------------------------
ifndef NO_COLOR
  ifeq ($(shell test -t 1 && echo tty),tty)
    COLOR := 1
  endif
endif

ifeq ($(COLOR),1)
  ESC     := $(shell printf '\033')
  RESET   := $(ESC)[0m
  BOLD    := $(ESC)[1m
  DIM     := $(ESC)[2m
  RED     := $(ESC)[31m
  GREEN   := $(ESC)[32m
  YELLOW  := $(ESC)[33m
  BLUE    := $(ESC)[34m
  CYAN    := $(ESC)[36m
endif

phase = printf "$(BOLD)$(BLUE)▶ %s$(RESET)\n" "$(1)"
step  = printf "  $(CYAN)→$(RESET) %s\n" "$(1)"
ok    = printf "  $(GREEN)✓$(RESET) %s\n" "$(1)"
warn  = printf "  $(YELLOW)⚠$(RESET) %s\n" "$(1)"
fail  = printf "  $(RED)✗$(RESET) %s\n" "$(1)"
tool  = printf "  $(CYAN)%-6s$(RESET) $(DIM)%s$(RESET)\n" "$(1)" "$(2)"

export COLOR
export NO_COLOR

# -----------------------------------------------------------------------------
# Toolchain y flags
# -----------------------------------------------------------------------------
CC          = gcc
CXX         = g++
CFLAGS      = -Wall -Wextra -Werror -g -MMD -MP -Iserver/include \
              -Iserver/lib/cjson
CJSON_FLAGS = -Wall -Wextra -g -Iserver/lib/cjson
CXXFLAGS    = -std=c++17 -Wall -Wextra -Werror -g -fPIC -MMD -MP \
              -Igui_client/src

# -----------------------------------------------------------------------------
# Rutas y fuentes
# -----------------------------------------------------------------------------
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
TEST_PORT   = 4242

# -----------------------------------------------------------------------------
# Entorno aislado
# -----------------------------------------------------------------------------
ENV_FILE    = .tap_env
STORE      := $(firstword $(wildcard $(HOME)/goinfre /goinfre/$(USER) \
              $(HOME)/sgoinfre /sgoinfre/$(USER)))
ifneq ($(STORE),)
ALT_DIR    ?= $(STORE)/the_answer_protocol
else
ALT_DIR    ?=
endif
ENV_PREFIX := $(shell cat $(ENV_FILE) 2>/dev/null)

ifneq ($(ENV_PREFIX),)
ENV_RUN := PATH="$(ENV_PREFIX)/bin:$$PATH" \
           PKG_CONFIG_PATH="$(ENV_PREFIX)/lib/pkgconfig:$(ENV_PREFIX)/share/pkgconfig"
else
ENV_RUN :=
endif

# -----------------------------------------------------------------------------
# Detección de Qt6
# -----------------------------------------------------------------------------
HAVE_QT := $(shell $(ENV_RUN) pkg-config --exists Qt6Widgets Qt6Network \
           && echo yes)
ifeq ($(HAVE_QT),yes)
QT_CFLAGS := $(shell $(ENV_RUN) pkg-config --cflags Qt6Widgets Qt6Network)
QT_LIBS   := $(shell $(ENV_RUN) pkg-config --libs Qt6Widgets Qt6Network)
ifneq ($(ENV_PREFIX),)
QT_LIBS   += -Wl,-rpath,$(ENV_PREFIX)/lib
endif
MOC_DIR   := $(shell $(ENV_RUN) pkg-config --variable=libexecdir Qt6Core)
MOC       := $(or $(wildcard $(MOC_DIR)/moc),$(wildcard $(ENV_PREFIX)/bin/moc),\
             $(shell command -v moc-qt6),$(shell command -v moc))
endif


# -----------------------------------------------------------------------------
# script
# -----------------------------------------------------------------------------
define SETUP_ENV_SCRIPT
ENV_FILE="$${1:-.tap_env}"
ALT_DIR="$${2:-}"
ENV_NAME="tap-gui"
CHANNEL="conda-forge"
PACKAGES=(qt6-main pkg-config cppcheck)
INSTALLER_URL="https://github.com/conda-forge/miniforge/releases/latest/download/Miniforge3-$$(uname -s)-$$(uname -m).sh"
SPACE_RE='no space left|disk quota|enospc|edquot|not enough[a-z ]*space|insufficient[a-z ]*space|free disk space|errno 28|errno 122'
LOG="$$(mktemp)"
CREATED_BASE=""
CONDA_BIN=""
PREFIX=""

trap 'rm -f "$$LOG"' EXIT

if [ "$${COLOR:-0}" = "1" ] || { [ -t 1 ] && [ -z "$${NO_COLOR:-}" ]; }; then
    C_BOLD=$$'\033[1m'
    C_DIM=$$'\033[2m'
    C_CYAN=$$'\033[36m'
    C_GREEN=$$'\033[32m'
    C_YELLOW=$$'\033[33m'
    C_RED=$$'\033[31m'
    C_RESET=$$'\033[0m'
else
    C_BOLD=; C_DIM=; C_CYAN=; C_GREEN=; C_YELLOW=; C_RED=; C_RESET=
fi

step() { printf "  $${C_CYAN}→$${C_RESET} %s\n" "$$*"; }
ok()   { printf "  $${C_GREEN}✓$${C_RESET} %s\n" "$$*"; }
warn() { printf "  $${C_YELLOW}⚠$${C_RESET} %s\n" "$$*"; }
fail() { printf "  $${C_RED}✗$${C_RESET} %s\n" "$$*"; }

env_ready()
{
    local prefix

    [ -f "$$ENV_FILE" ] || return 1
    prefix="$$(cat "$$ENV_FILE")"
    [ -f "$$prefix/lib/pkgconfig/Qt6Widgets.pc" ] && [ -x "$$prefix/bin/cppcheck" ]
}

find_conda()
{
    local candidate

    CONDA_BIN="$$(type -P conda)"
    [ -n "$$CONDA_BIN" ] && return 0
    for candidate in "$$HOME/miniforge3" "$$HOME/miniconda3" "$$HOME/anaconda3" \
        "$$HOME/mambaforge" "/opt/conda" "$${ALT_DIR:+$$ALT_DIR/miniforge3}"; do
        if [ -n "$$candidate" ] && [ -x "$$candidate/bin/conda" ]; then
            CONDA_BIN="$$candidate/bin/conda"
            return 0
        fi
    done
    return 1
}

download_installer()
{
    local target="$$1"

    step "Downloading Miniforge (conda) installer..."
    if command -v curl > /dev/null; then
        curl -fsSL "$$INSTALLER_URL" -o "$$target"
    elif command -v wget > /dev/null; then
        wget -q "$$INSTALLER_URL" -O "$$target"
    else
        fail "curl or wget is required to install conda"
        return 1
    fi
}

install_conda()
{
    local base="$$1"
    local installer

    installer="$$(mktemp "$${TMPDIR:-/tmp}/miniforge.XXXXXX.sh")"
    download_installer "$$installer" || { rm -f "$$installer"; return 1; }
    step "Installing conda into $$base ..."
    CREATED_BASE="$$base"
    bash "$$installer" -b -p "$$base" >> "$$LOG" 2>&1
    local status=$$?
    rm -f "$$installer"
    [ "$$status" -eq 0 ] || return 1
    CONDA_BIN="$$base/bin/conda"
}

create_env()
{
    local mode="$$1"
    local target=(-n "$$ENV_NAME")

    [ "$$mode" = "alt" ] && target=(-p "$$ALT_DIR/envs/$$ENV_NAME")
    step "Creating environment ($${target[*]}) with: $${PACKAGES[*]}"
    "$$CONDA_BIN" create -y "$${target[@]}" -c "$$CHANNEL" --override-channels \
        "$${PACKAGES[@]}" >> "$$LOG" 2>&1 || return 1
    if [ "$$mode" = "alt" ]; then
        PREFIX="$$ALT_DIR/envs/$$ENV_NAME"
    else
        PREFIX="$$("$$CONDA_BIN" run -n "$$ENV_NAME" sh -c 'echo "$$CONDA_PREFIX"')"
    fi
    [ -f "$$PREFIX/lib/pkgconfig/Qt6Widgets.pc" ]
}

attempt()
{
    local mode="$$1"

    : > "$$LOG"
    if [ "$$mode" = "alt" ]; then
        mkdir -p "$$ALT_DIR/pkgs" "$$ALT_DIR/tmp" "$$ALT_DIR/envs" || return 1
        export CONDA_PKGS_DIRS="$$ALT_DIR/pkgs"
        export TMPDIR="$$ALT_DIR/tmp"
    fi
    if ! find_conda; then
        if [ "$$mode" = "alt" ]; then
            install_conda "$$ALT_DIR/miniforge3" || return 1
        else
            install_conda "$$HOME/miniforge3" || return 1
        fi
    else
        step "conda found: $$CONDA_BIN"
        CREATED_BASE=""
    fi
    create_env "$$mode"
}

failed_for_space()
{
    grep -q -i -E "$$SPACE_RE" "$$LOG"
}

cleanup_failed_attempt()
{
    step "Cleaning the partial installation to free space..."
    if [ -n "$$CONDA_BIN" ] && [ -x "$$CONDA_BIN" ]; then
        "$$CONDA_BIN" env remove -y -n "$$ENV_NAME" > /dev/null 2>&1
        "$$CONDA_BIN" clean -a -y > /dev/null 2>&1
    fi
    [ -n "$$CREATED_BASE" ] && rm -rf "$$CREATED_BASE"
    CONDA_BIN=""
    CREATED_BASE=""
}

ask_alt_dir()
{
    if [ -n "$$ALT_DIR" ]; then
        return 0
    fi
    if [ -t 0 ]; then
        printf '  %s Not enough disk space. Folder for the full install: ' "$${C_YELLOW}?$${C_RESET}"
        read -r ALT_DIR
    fi
    if [ -z "$$ALT_DIR" ]; then
        warn "Not enough disk space. Run again with: make install ALT_DIR=/path/with/space"
        return 1
    fi
}

finish()
{
    printf '%s\n' "$$PREFIX" > "$$ENV_FILE"
    ok "Environment: $$PREFIX"
    ok "Qt6, pkg-config and cppcheck are now used automatically by make."
}

main()
{
    if env_ready; then
        ok "Environment already installed: $$(cat "$$ENV_FILE")"
        return 0
    fi
    step "Free space: $$(df -Ph "$$HOME" | awk 'NR==2 {print $$4}') in your home directory"
    if attempt normal; then
        finish
        return 0
    fi
    if ! failed_for_space; then
        fail "Installation failed (not a disk space problem). Last log lines:"
        tail -n 25 "$$LOG"
        return 1
    fi
    warn "Installation failed: not enough disk space."
    cleanup_failed_attempt
    ask_alt_dir || return 1
    ALT_DIR="$$(mkdir -p "$$ALT_DIR" && cd "$$ALT_DIR" && pwd)" || return 1
    step "Retrying everything inside $$ALT_DIR"
    if attempt alt; then
        finish
        return 0
    fi
    fail "Installation failed again. Last log lines:"
    tail -n 25 "$$LOG"
    return 1
}

main "$$@"
endef
export SETUP_ENV_SCRIPT

# -----------------------------------------------------------------------------
# Target por defecto
# -----------------------------------------------------------------------------
.DEFAULT_GOAL := all

ifeq ($(HAVE_QT),yes)
ALL_TARGETS := $(SERVER_BIN) $(CLI_BIN) $(GUI_BIN)
ALL_DONE    := $(call ok,All targets built: $(ALL_TARGETS))
else
ALL_TARGETS := $(SERVER_BIN) $(CLI_BIN)
ALL_DONE    := $(call ok,Built: $(ALL_TARGETS)) && \
               $(call warn,Qt6 not found — GUI not built (run 'make install'))
endif

all: $(ALL_TARGETS)
	@$(call phase,DONE)
	@$(ALL_DONE)

# -----------------------------------------------------------------------------
# Compilación
# -----------------------------------------------------------------------------
$(SERVER_BIN): $(SERVER_OBJS) $(CJSON_OBJ)
	@$(call tool,LD,$@)
	@$(CC) $(CFLAGS) -o $@ $^

$(CLI_BIN): $(CLI_OBJS) $(CJSON_OBJ)
	@$(call tool,LD,$@)
	@$(CC) $(CFLAGS) -o $@ $^

$(GUI_BIN): $(GUI_OBJS) $(GUI_MAIN)
	@test "$(HAVE_QT)" = yes || { \
	    $(call fail,Qt6 missing — run 'make install'); exit 1; }
	@$(call tool,LD,$@)
	@$(CXX) $(CXXFLAGS) -o $@ $^ $(QT_LIBS)

$(SMOKE_BIN): $(GUI_OBJS) $(SMOKE_OBJ)
	@$(call tool,LD,$@)
	@$(CXX) $(CXXFLAGS) -o $@ $^ $(QT_LIBS)

server/src/%.o: server/src/%.c
	@$(call tool,CC,$<)
	@$(CC) $(CFLAGS) -c $< -o $@ || { $(call fail,Failed: $<); exit 1; }

$(CJSON_OBJ): $(CJSON_SRC)
	@$(call tool,CC,$<)
	@$(CC) $(CJSON_FLAGS) -c $< -o $@ || { $(call fail,Failed: $<); exit 1; }

cli_client/%.o: cli_client/%.c
	@$(call tool,CC,$<)
	@$(CC) $(CFLAGS) -Icli_client -c $< -o $@ || { $(call fail,Failed: $<); exit 1; }

$(GUI_BUILD):
	@mkdir -p $@

$(GUI_BUILD)/moc_%.cpp: $(GUI_DIR)/src/%.hpp | $(GUI_BUILD)
	@$(call tool,MOC,$<)
	@$(MOC) $< -o $@ || { $(call fail,MOC failed: $<); exit 1; }

$(GUI_BUILD)/%.o: $(GUI_BUILD)/%.cpp
	@$(call tool,CXX,$<)
	@$(CXX) $(CXXFLAGS) $(QT_CFLAGS) -c $< -o $@ || { $(call fail,Failed: $<); exit 1; }

$(GUI_BUILD)/%.o: $(GUI_DIR)/src/%.cpp | $(GUI_BUILD)
	@$(call tool,CXX,$<)
	@$(CXX) $(CXXFLAGS) $(QT_CFLAGS) -c $< -o $@ || { $(call fail,Failed: $<); exit 1; }

$(SMOKE_OBJ): $(GUI_DIR)/tests/gui_smoke.cpp | $(GUI_BUILD)
	@$(call tool,CXX,$<)
	@$(CXX) $(CXXFLAGS) $(QT_CFLAGS) -c $< -o $@ || { $(call fail,Failed: $<); exit 1; }

# -----------------------------------------------------------------------------
# Entorno 
# -----------------------------------------------------------------------------
install:
	@$(call phase,INSTALL)
	@printf '%s\n' "$$SETUP_ENV_SCRIPT" > .tap_setup_env.tmp.sh; \
	    trap 'rm -f .tap_setup_env.tmp.sh' EXIT; \
	    bash .tap_setup_env.tmp.sh $(ENV_FILE) "$(ALT_DIR)"; \
	    s=$$?; \
	    if [ $$s -eq 0 ]; then $(call ok,Environment ready); fi; \
	    exit $$s

dump-setup:
	@$(call phase,DUMP SETUP)
	@printf '%s\n' "$$SETUP_ENV_SCRIPT" > .tap_setup_env.sh
	@$(call ok,Wrote .tap_setup_env.sh — run with: bash .tap_setup_env.sh)

env-clean:
	@$(call phase,CLEAN ENV)
	@if [ -f $(ENV_FILE) ]; then \
	    printf "  $(CYAN)→$(RESET) Removing %s\n" "$$(cat $(ENV_FILE))"; \
	    rm -rf "$$(cat $(ENV_FILE))" $(ENV_FILE); \
	    printf "  $(GREEN)✓$(RESET) Environment removed\n"; \
	else \
	    printf "  $(YELLOW)⚠$(RESET) No environment recorded in $(ENV_FILE)\n"; \
	fi

# -----------------------------------------------------------------------------
# Ejecución
# -----------------------------------------------------------------------------
run-server: $(SERVER_BIN)
	@$(call phase,RUN SERVER)
	@$(call step,$(SERVER_BIN) $(WORLD_FILE) :$(PORT))
	@./$(SERVER_BIN) $(WORLD_FILE)

run-client: $(CLI_BIN)
	@$(call phase,RUN CLIENT)
	@./$(CLI_BIN)

run-client-gui: $(GUI_BIN)
	@$(call phase,RUN GUI CLIENT)
	@$(ENV_RUN) ./$(GUI_BIN)

# -----------------------------------------------------------------------------
# Calidad
# -----------------------------------------------------------------------------
lint:
	@$(call phase,LINT)
	@$(ENV_RUN) which cppcheck > /dev/null || { \
	    $(call fail,cppcheck not installed — run 'make install'); exit 1; }
	@$(call step,Analysing C sources)
	@$(ENV_RUN) cppcheck --enable=warning,style,performance,portability \
	    --check-level=exhaustive \
	    --suppress=missingIncludeSystem --suppress=constParameterPointer \
	    --suppress=constVariablePointer --suppress=constParameter --suppress=constParameterCallback \
	    --suppress=unusedFunction --suppress=variableScope --inline-suppr \
	    --error-exitcode=1 -Iserver/include -Iserver/lib/cjson \
	    -Icli_client server/src cli_client
	@$(call step,Analysing C++ sources)
	@$(ENV_RUN) cppcheck --language=c++ --std=c++17 \
	    --enable=warning,style,performance,portability \
	    --suppress=missingIncludeSystem --suppress=constParameterPointer \
	    --suppress=constVariablePointer --suppress=constParameter --suppress=constParameterCallback \
	    --suppress=unusedFunction --suppress=variableScope \
	    --suppress=unknownMacro --suppress=useStlAlgorithm --error-exitcode=1 \
	    $(GUI_DIR)/src $(GUI_DIR)/tests
	@$(call ok,Lint clean)

# -----------------------------------------------------------------------------
# Tests
# -----------------------------------------------------------------------------
test: $(SERVER_BIN)
	@$(call phase,TEST)
	@./$(SERVER_BIN) $(WORLD_FILE) > /dev/null 2>&1 & \
	    pid=$$!; \
	    sleep 1; \
	    printf "  $(CYAN)→$(RESET) Smoke tests on port $(TEST_PORT)\n"; \
	    output=$$(bash -c 'exec 3<>/dev/tcp/127.0.0.1/4242 || exit 1; \
	        IFS= read -r greeting <&3 || exit 1; \
	        [ "$${greeting}" = "OK hello proto=1" ] || exit 1; \
	        printf "CONNECT make_audit\n" >&3 || exit 1; \
	        IFS= read -r connected <&3 || exit 1; \
	        [ "$${connected}" = "OK connected" ] || exit 1; \
	        IFS= read -r stats <&3 || exit 1; \
	        case "$${stats}" in EVT\ STATS\ players=*) ;; *) exit 1;; esac; \
	        printf "LOOK\n" >&3 || exit 1; \
	        IFS= read -r look <&3 || exit 1; \
	        case "$${look}" in OK*loc.nexus_plaza*) ;; *) exit 1;; esac; \
	        printf "MOVE north\n" >&3 || exit 1; \
	        IFS= read -r moved <&3 || exit 1; \
	        [ "$${moved}" = "OK room=loc.archive_hall" ] || exit 1; \
	        printf "STATUS\n" >&3 || exit 1; \
	        IFS= read -r status <&3 || exit 1; \
	        case "$${status}" in OK*\"hp\":100*) ;; *) exit 1;; esac; \
	        printf "QUIT\n" >&3' 2>/dev/null) || status=$$?; \
	    kill $$pid 2>/dev/null; wait $$pid 2>/dev/null; \
	    status=$${status:-0}; \
	    if [ $$status -eq 0 ]; then \
	        printf "  $(GREEN)✓$(RESET) All tests passed\n"; \
	    else \
	        printf "  $(RED)✗$(RESET) Tests failed (exit $$status)\n"; \
	    fi; \
	    exit $$status

test-gui: $(SERVER_BIN) $(SMOKE_BIN)
	@$(call phase,TEST GUI)
	@./$(SERVER_BIN) $(WORLD_FILE) > /dev/null 2>&1 & \
	    pid=$$!; \
	    sleep 1; \
	    printf "  $(CYAN)→$(RESET) Headless Qt smoke tests on port $(TEST_PORT)\n"; \
	    $(ENV_RUN) QT_QPA_PLATFORM=offscreen ./$(SMOKE_BIN) $(TEST_PORT); status=$$?; \
	    kill $$pid 2>/dev/null; \
	    if [ $$status -eq 0 ]; then \
	        printf "  $(GREEN)✓$(RESET) GUI smoke tests passed\n"; \
	    else \
	        printf "  $(RED)✗$(RESET) GUI smoke tests failed (exit $$status)\n"; \
	    fi; \
	    exit $$status

# -----------------------------------------------------------------------------
# Limpieza
# -----------------------------------------------------------------------------
clean:
	@$(call phase,CLEAN)
	@rm -f $(SERVER_OBJS) $(CJSON_OBJ) $(CLI_OBJS) $(SERVER_OBJS:.o=.d) \
	    $(CLI_OBJS:.o=.d) $(SERVER_BIN) $(CLI_BIN) $(GUI_BIN) $(SMOKE_BIN)
	@rm -rf $(GUI_BUILD)
	@rm -f .tap_setup_env.tmp.sh .tap_setup_env.sh
	@$(call ok,Build artifacts removed)

re: clean all

# -----------------------------------------------------------------------------
# Ayuda
# -----------------------------------------------------------------------------
help:
	@printf "$(BOLD)The Answer Protocol — available targets$(RESET)\n\n"
	@printf "  $(CYAN)all$(RESET)              Build all available targets\n"
	@printf "  $(CYAN)install$(RESET)          Install deps in isolated env (embedded script)\n"
	@printf "  $(CYAN)dump-setup$(RESET)       Dump embedded setup script for inspection\n"
	@printf "  $(CYAN)run-server$(RESET)       Start server on port $(PORT)\n"
	@printf "  $(CYAN)run-client$(RESET)       Start CLI client\n"
	@printf "  $(CYAN)run-client-gui$(RESET)   Start Qt GUI client\n"
	@printf "  $(CYAN)test$(RESET)             Run server smoke tests\n"
	@printf "  $(CYAN)test-gui$(RESET)         Run Qt smoke tests (headless)\n"
	@printf "  $(CYAN)lint$(RESET)             Run cppcheck static analysis\n"
	@printf "  $(CYAN)clean$(RESET)            Remove build artifacts\n"
	@printf "  $(CYAN)env-clean$(RESET)        Remove isolated environment\n"
	@printf "  $(CYAN)re$(RESET)               clean + all\n"
	@printf "  $(CYAN)help$(RESET)             This message\n"
	@printf "\nOutput control:\n"
	@printf "  $(DIM)NO_COLOR=1$(RESET)  Disable colored output\n"
	@printf "  $(DIM)COLOR=1$(RESET)     Force colored output (even when piped)\n"

# -----------------------------------------------------------------------------
# Includes de dependencias (.d)
# -----------------------------------------------------------------------------
-include $(SERVER_OBJS:.o=.d) $(CLI_OBJS:.o=.d)
-include $(wildcard $(GUI_BUILD)/*.d)

.PHONY: all install dump-setup env-clean run-server run-client run-client-gui \
        lint test test-gui clean re help
