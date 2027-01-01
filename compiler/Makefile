# make                                      builds ./lily
# make MODULES="interpreter export-c"       the same, with more modules in it: each is a folder in modules/
# make liblily.a                            Lily for programs in C: modules/interpreter/lily.h and this
# make test                                 every check (needs python3)
# make security                             only the attacks
# make ffi                                  only calling C, on every chip that has a compiler and an emulator here
# make bindings                             the definitions of each system for C, Python, Julia, C# and Rust, in build/bindings
# make format                               lays out the C and Python code
.DEFAULT_GOAL := lily
MODULES ?= interpreter
CC ?= cc
CFLAGS ?= -O2 -g
FLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wshadow -Wno-misleading-indentation -Wno-clobbered -Wno-type-limits -Ibuild
# where the functions of other libraries are found
DL = $(shell [ "$$(uname)" = Linux ] && echo -ldl -lpthread)

CORE = $(wildcard core/*.c)
RUN = $(CORE) $(wildcard modules/interpreter/*.c)
ALL = $(CORE) $(wildcard command/*.c) $(foreach m,$(MODULES),$(wildcard modules/$(m)/*.c))
HEADERS = $(wildcard core/*.h core/lower/* modules/*/*.h modules/*/*.inc)
SCRIPTS = $(wildcard command/*.lil) $(foreach m,$(MODULES),$(wildcard modules/$(m)/*.lil))
LISTS = build/library.inc build/contexts.inc build/scripts.inc build/modules.inc

lily: $(ALL) $(HEADERS) $(LISTS)
	$(CC) $(FLAGS) $(CFLAGS) $(ALL) -o $@ -lm $(DL)
# for the tests: stops at the first wrong step in memory, and writes nonsense over whatever is not needed any more
lily-checked: $(ALL) $(HEADERS) $(LISTS)
	$(CC) $(FLAGS) -DLILY_SPOIL -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all $(ALL) -o $@ -lm $(DL)
# for Windows, made anywhere mingw is installed
lily.exe: $(ALL) $(HEADERS) $(LISTS) ../assets/lily.ico
	echo '1 ICON "../assets/lily.ico"' | x86_64-w64-mingw32-windres -O coff -o build/icon.o
	x86_64-w64-mingw32-gcc $(FLAGS) -D__USE_MINGW_ANSI_STDIO=1 $(CFLAGS) $(ALL) build/icon.o -o $@ -static -lm
liblily.a: $(RUN) $(HEADERS) build/library.inc build/contexts.inc
	rm -rf build/o && mkdir -p build/o && cd build/o && $(CC) $(FLAGS) -I.. $(CFLAGS) -fPIC -c $(RUN:%=../../%)
	rm -f $@ && $(AR) rcs $@ build/o/*.o
liblily.so: $(RUN) $(HEADERS) build/library.inc build/contexts.inc
	$(CC) $(FLAGS) $(CFLAGS) -fPIC -shared $(RUN) -o $@ -lm $(DL)

# What is written in Lily travels inside as text: the library, what each context is, and the programs of the
# command and its modules.
AS_TEXT = for f in $(1); do echo "{\"$$(basename $$f .lil)\", \"$$f\","; sed -e 's/\\/\\\\/g' -e 's/"/\\"/g' -e 's/^/"/' -e 's/$$/\\n"/' $$f; echo '},'; done > $@
build/library.inc: $(wildcard library/*.lil)
	@mkdir -p build
	@$(call AS_TEXT,$^)
build/contexts.inc: $(wildcard contexts/*.lil)
	@mkdir -p build
	@$(call AS_TEXT,$^)
build/scripts.inc: $(SCRIPTS) build/modules.inc
	@$(call AS_TEXT,$(SCRIPTS))
# written again only when MODULES changed
build/modules.inc: always
	@mkdir -p build
	@{ for m in $(MODULES); do echo "extern const LilyModule lily_module_$$m;"; done; echo "const LilyModule *const lily_modules[] = {"; for m in $(MODULES); do echo "&lily_module_$$m,"; done; echo "NULL};"; } | sed 's/-/_/g' > $@.new
	@if cmp -s $@.new $@; then rm $@.new; else mv $@.new $@; fi

test: lily liblily.a
	$(MAKE) lily-checked MODULES="interpreter export-c"
	python3 tests/run.py
ffi:
	$(MAKE) lily-checked MODULES="interpreter export-c"
	python3 tests/ffi.py
security:
	$(MAKE) lily-checked MODULES="interpreter export-c"
	python3 tests/security.py
clean:
	rm -rf lily lily-checked lily.exe liblily.a liblily.so build
bindings: lily
	./lily run tools/bindings.lil
format:
	clang-format -i $(wildcard core/*.c core/lower/*.[ch] command/*.c modules/*/*.c)
	black -q -l 120 tests ../prover
.PHONY: test ffi security bindings clean format always
