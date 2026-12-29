UNAMEOS = $(shell uname)

CFLAGS ?= -O2
COMMON_CFLAGS = -Wall -Wextra -std=c99 -pedantic -Ithirdparty -Ibuild -DPENGER
COMMON_LIBS   = -lm

# Linux 托盘 (StatusNotifierItem + XEmbed 回退): 检测到 libayatana-appindicator 时启用
TRAY_CFLAGS =
TRAY_LIBS   =
ifeq ($(UNAMEOS),Linux)
TRAY_CFLAGS = $(shell pkg-config --cflags ayatana-appindicator3-0.1 2>/dev/null)
TRAY_LIBS   = $(shell pkg-config --libs ayatana-appindicator3-0.1 2>/dev/null)
ifneq ($(strip $(TRAY_LIBS)),)
TRAY_CFLAGS += -DSOWON_TRAY -Wno-deprecated-declarations
endif
endif

RGFW_CFLAGS = $(COMMON_CFLAGS) $(CFLAGS) $(TRAY_CFLAGS)
ifeq ($(UNAMEOS),Darwin)
RGFW_LIBS = $(COMMON_LIBS) -framework CoreVideo -framework Cocoa -framework OpenGL -framework IOKit
else
RGFW_LIBS = -lX11 -lXrandr -lGLX -lGL $(COMMON_LIBS) $(TRAY_LIBS)
endif

PREFIX  ?= /usr/local
DESTDIR ?=
INSTALL ?= install

# 非 Windows 平台编译时内嵌窗口/任务栏图标
ICON_HEADER = build/sowon_icon.h

.PHONY: all
all: sowon

sowon: src/main.c src/common.c src/tray_linux.c build/digits.h build/penger_walk_sheet.h $(ICON_HEADER)
	$(CC) $(RGFW_CFLAGS) -o sowon src/main.c $(LDFLAGS) $(RGFW_LIBS)

build/digits.h: build/png2c ./assets/digits.png
	./build/png2c ./assets/digits.png digits > build/digits.h

build/penger_walk_sheet.h: build/png2c ./assets/penger_walk_sheet.png
	./build/png2c ./assets/penger_walk_sheet.png penger > build/penger_walk_sheet.h

build/sowon_icon.h: build/png2c packaging/icons/48x48/sowon.png
	./build/png2c packaging/icons/48x48/sowon.png sowon_icon > build/sowon_icon.h

build/png2c: src/png2c.c | build
	$(CC) $(COMMON_CFLAGS) -o build/png2c src/png2c.c -lm

build:
	mkdir -pv build

.PHONY: install
install: sowon packaging/sowon.desktop docs/sowon.6
	$(INSTALL) -Dm755 ./sowon "$(DESTDIR)$(PREFIX)/bin/sowon"
	$(INSTALL) -Dm644 packaging/sowon.desktop "$(DESTDIR)$(PREFIX)/share/applications/sowon.desktop"
	$(INSTALL) -Dm644 docs/sowon.6 "$(DESTDIR)$(PREFIX)/share/man/man6/sowon.6"
	for size in 16 32 48 256; do \
		$(INSTALL) -Dm644 packaging/icons/$${size}x$${size}/sowon.png \
			"$(DESTDIR)$(PREFIX)/share/icons/hicolor/$${size}x$${size}/apps/sowon.png"; \
	done

.PHONY: clean
clean:
	rm -rf sowon build
