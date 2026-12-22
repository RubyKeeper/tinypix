TARGET      := tinypix
CC          := gcc
BUILD_DIR   := build
SRC_DIR     := src

PKG_CFLAGS  := $(shell pkg-config --cflags gtk+-3.0 fontconfig pangoft2 libwebp)
PKG_LIBS    := $(shell pkg-config --libs gtk+-3.0 fontconfig pangoft2 libwebp) -lm

WARN_FLAGS  := -Wall -Wextra -Wpedantic -Wshadow
DEP_FLAGS   := -MMD -MP
BASE_CFLAGS := -std=c11 $(WARN_FLAGS) $(DEP_FLAGS) -I$(SRC_DIR) $(PKG_CFLAGS)

RPATH_DIRS  := /lib/x86_64-linux-gnu:/usr/lib/x86_64-linux-gnu:/lib64:/usr/lib64:/lib:/usr/lib:$$ORIGIN/lib
RPATH_FLAGS := -Wl,--disable-new-dtags -Wl,-rpath,'$(RPATH_DIRS)'

CFLAGS      ?= -O2 -DNDEBUG
LDFLAGS     ?= -s -Wl,--as-needed $(RPATH_FLAGS)

SRCS        := $(wildcard $(SRC_DIR)/*.c $(SRC_DIR)/core/*.c $(SRC_DIR)/ui/*.c)
CORE_SRCS   := $(SRC_DIR)/app_state.c $(wildcard $(SRC_DIR)/core/*.c)
OBJS        := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SRCS))

# Иконки, вшитые в бинарник через GResource
DATA_DIR    := data
RES_XML     := $(DATA_DIR)/tinypix.gresource.xml
RES_FILES   := $(shell glib-compile-resources --sourcedir=$(DATA_DIR) --generate-dependencies $(RES_XML))
RES_C       := $(BUILD_DIR)/resources.c
RES_O       := $(BUILD_DIR)/resources.o
OBJS        += $(RES_O)

DEPS        := $(OBJS:.o=.d)

# Версия задаётся явно, чтобы случайно не перезаписать уже выпущенный архив:
#   make dist VERSION=1.0.1
DIST_NAME   = tinypix-v$(VERSION)-linux-x86_64

PREFIX     ?= /usr/local
BINDIR      = $(PREFIX)/bin
DATADIR     = $(PREFIX)/share
DESKTOPDIR  = $(DATADIR)/applications
ICONDIR     = $(DATADIR)/icons/hicolor/scalable/apps

.PHONY: all debug clean run install uninstall install-user uninstall-user dist test

all: $(TARGET)

debug:
	$(MAKE) clean
	$(MAKE) CFLAGS="-O0 -g -fsanitize=address,undefined" LDFLAGS="-fsanitize=address,undefined $(RPATH_FLAGS)" $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) -o $@ $(PKG_LIBS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(BASE_CFLAGS) $(CFLAGS) -c $< -o $@

$(RES_C): $(RES_XML) $(RES_FILES)
	@mkdir -p $(dir $@)
	glib-compile-resources --sourcedir=$(DATA_DIR) --generate-source --target=$@ $<

# Сгенерированный код содержит длинные строковые литералы — без -Wpedantic
$(RES_O): $(RES_C)
	$(CC) -std=c11 $(DEP_FLAGS) $(PKG_CFLAGS) $(CFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

install: $(TARGET)
	install -D -m 0755 $(TARGET) $(DESTDIR)$(BINDIR)/$(TARGET)
	install -D -m 0644 tinypix.desktop $(DESTDIR)$(DESKTOPDIR)/tinypix.desktop
	install -D -m 0644 $(DATA_DIR)/icons/scalable/apps/org.tinypix.editor.svg $(DESTDIR)$(ICONDIR)/org.tinypix.editor.svg

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/$(TARGET)
	rm -f $(DESTDIR)$(DESKTOPDIR)/tinypix.desktop
	rm -f $(DESTDIR)$(ICONDIR)/org.tinypix.editor.svg

install-user: $(TARGET)
	./install.sh

uninstall-user:
	./uninstall.sh

test:
	@mkdir -p $(BUILD_DIR)
	$(CC) -std=c11 $(WARN_FLAGS) -I$(SRC_DIR) $(PKG_CFLAGS) -O1 -g -fsanitize=address,undefined tests/test_core.c $(CORE_SRCS) -o $(BUILD_DIR)/test_core $(PKG_LIBS) -fsanitize=address,undefined $(RPATH_FLAGS)
	LSAN_OPTIONS=suppressions=tests/lsan.supp ./$(BUILD_DIR)/test_core

# Портативный архив: бинарник + скрипты установки/удаления + несистемные библиотеки в lib/ + иконка для меню
dist: $(TARGET)
	@test -n "$(VERSION)" || { echo "Укажите версию: make dist VERSION=1.0.1"; exit 1; }
	@test ! -e $(DIST_NAME).tar.gz || { echo "$(DIST_NAME).tar.gz уже существует"; exit 1; }
	rm -rf $(BUILD_DIR)/dist
	mkdir -p $(BUILD_DIR)/dist/tinypix/fonts $(BUILD_DIR)/dist/tinypix/lib $(BUILD_DIR)/dist/tinypix/data/icons/scalable/apps
	install -m 0755 $(TARGET) install.sh uninstall.sh register.sh $(BUILD_DIR)/dist/tinypix/
	install -m 0644 tinypix.desktop README.md LICENSE $(BUILD_DIR)/dist/tinypix/
	@if ls lib/*.so* >/dev/null 2>&1; then cp -P lib/*.so* $(BUILD_DIR)/dist/tinypix/lib/; fi
	install -m 0644 $(DATA_DIR)/icons/scalable/apps/org.tinypix.editor.svg $(BUILD_DIR)/dist/tinypix/data/icons/scalable/apps/
	tar -C $(BUILD_DIR)/dist -czf $(DIST_NAME).tar.gz tinypix
	rm -rf $(BUILD_DIR)/dist

clean:
	rm -rf $(BUILD_DIR) $(TARGET)

-include $(DEPS)
