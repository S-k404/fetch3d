PREFIX ?= /usr/local
UNAME_S := $(shell uname -s)
LDLIBS = -lm
ifeq ($(UNAME_S),Darwin)
LDLIBS += -framework CoreGraphics
endif

fetch3d: fetch3d.c
	cc -O2 -Wall -o fetch3d fetch3d.c $(LDLIBS)

install: fetch3d
	install -m 755 fetch3d $(PREFIX)/bin/fetch3d

uninstall:
	rm -f $(PREFIX)/bin/fetch3d

clean:
	rm -f fetch3d

.PHONY: install uninstall clean
