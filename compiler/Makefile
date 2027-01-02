# make                                      builds ./lily
# make MODULES="interpreter shorter longer export-c"       the same, with more modules in it: each is a folder in modules/
# make liblily.a                            Lily for programs in C: modules/interpreter/lily.h and this
# make test                                 the quick tests, for after every change (needs python3)
# make test SET=numbers                     another set: language, numbers, machines, safety. tests/run.py says what is in them
# make test SET=full                        every check, before a version is complete
# make security                             only the attacks
# make ffi                                  only calling C, on every chip that has a compiler and an emulator here
# make bindings                             the definitions of each system for C, Python, Julia, C# and Rust, in build/bindings
# make grammar                              a parser in Python from ../grammar/Lily.g4, for the tests and the prover (needs Java)
# make format                               lays out the C and Python code
.DEFAULT_GOAL := lily
MODULES ?= interpreter shorter longer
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

# Each file of C is compiled by itself, and again only if it or something it includes has changed. make -j8 does eight at a time
CHECKS = -DLILY_SPOIL -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
build/plain/%.o: %.c Makefile | $(LISTS)
	@mkdir -p $(@D)
	$(CC) $(FLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
build/checked/%.o: %.c Makefile | $(LISTS)
	@mkdir -p $(@D)
	$(CC) $(FLAGS) $(CHECKS) -MMD -MP -c $< -o $@
build/shared/%.o: %.c Makefile | $(LISTS)
	@mkdir -p $(@D)
	$(CC) $(FLAGS) $(CFLAGS) -fPIC -MMD -MP -c $< -o $@
-include $(wildcard build/plain/*/*.d build/plain/*/*/*.d build/checked/*/*.d build/checked/*/*/*.d build/shared/*/*.d build/shared/*/*/*.d)

lily: $(ALL:%.c=build/plain/%.o) build/modules.inc
	$(CC) $(CFLAGS) $(filter %.o,$^) -o $@ -lm $(DL)
# for the tests: stops at the first wrong step in memory, and writes nonsense over whatever is not needed any more
lily-checked: $(ALL:%.c=build/checked/%.o) build/modules.inc
	$(CC) $(CHECKS) $(filter %.o,$^) -o $@ -lm $(DL)
# for Windows, made anywhere mingw is installed
lily.exe: $(ALL) $(HEADERS) $(LISTS) ../assets/lily.ico ../assets/lily.manifest
	printf '1 ICON "../assets/lily.ico"\n1 24 "../assets/lily.manifest"\n' | x86_64-w64-mingw32-windres -O coff -o build/icon.o
	x86_64-w64-mingw32-gcc $(FLAGS) -D__USE_MINGW_ANSI_STDIO=1 $(CFLAGS) $(ALL) build/icon.o -o $@ -static -lm
liblily.a: $(RUN:%.c=build/shared/%.o)
	rm -f $@ && $(AR) rcs $@ $^
liblily.so: $(RUN:%.c=build/shared/%.o)
	$(CC) -shared $^ -o $@ -lm $(DL)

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

SET ?= quick
ready:
	@$(MAKE) --no-print-directory -s -j8 lily liblily.a
	@$(MAKE) --no-print-directory -s -j8 lily-checked MODULES="interpreter shorter longer export-c"
test: ready
	@python3 tests/run.py $(SET)
ffi: ready
	python3 tests/ffi.py
security: ready
	python3 tests/security.py
clean:
	rm -rf lily lily-checked lily.exe liblily.a liblily.so build
bindings: lily
	./lily run tools/bindings.lil
# ANTLR is fetched once. Other copies of it: make grammar ANTLR=/somewhere/antlr.jar
ANTLR ?= build/antlr-4.13.2-complete.jar
build/antlr-4.13.2-complete.jar:
	@mkdir -p build
	curl -fsSL -o $@.new https://www.antlr.org/download/antlr-4.13.2-complete.jar
	echo "eae2dfa119a64327444672aff63e9ec35a20180dc5b8090b7a6ab85125df4d76  $@.new" | sha256sum -c - && mv $@.new $@
grammar: $(ANTLR)
	java -jar $(ANTLR) -Dlanguage=Python3 -visitor -no-listener -Werror -Xexact-output-dir -o ../grammar/generated ../grammar/Lily.g4
	cd ../grammar/generated && rm -f *.interp *.tokens && tr -d '\r' < ../Lily.g4 | sha256sum | cut -c1-64 > made-from
format:
	clang-format -i $(wildcard core/*.c core/lower/*.[ch] command/*.c modules/*/*.c)
	black -q -l 120 tests ../prover
.PHONY: test ready ffi security bindings grammar clean format always
