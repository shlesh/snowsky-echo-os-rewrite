# sdk/Makefile -- build GILB programs (.APP files; sdk/README.md).
#
#   make -C sdk                       every example and game, into sdk/build/
#   make -C sdk games                 the games (docs/GAMES.md)
#   make -C sdk APP=hello             one of them
#
# A program of your own: copy examples/hello to examples/<name>, then make -C sdk APP=<name>
# (NAME= sets the name the player's list shows; default: the folder's name. API_MIN= the API version
# it needs, default 1: an older GILB refuses it. sdk/API.md has what each version adds).
# Needs arm-none-eabi-gcc and python3 (WSL / Linux / macOS), the same as the firmware.

CC      := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
PYTHON  := python3
ARCH    := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft
CFLAGS  := $(ARCH) -Os -Wall -ffreestanding -fno-builtin -ffunction-sections -fdata-sections -Iinclude
LDFLAGS := $(ARCH) -nostdlib -nostartfiles -T app.ld -Wl,--gc-sections
OUT     := build

# games/<name>: a game's files and games/kit's, with the name and the API version they need
GAMES := $(filter-out kit tests,$(notdir $(wildcard games/*)))
NAME_adder   := Adder (snake)
NAME_rowfall := Rowfall (blocks)
NAME_wallop  := Wallop (bricks)
APPS := $(if $(APP),$(APP),$(notdir $(wildcard examples/*)) $(GAMES))
app_file = $(OUT)/$(shell echo $(1) | tr a-z A-Z | cut -c1-8).APP
app_src  = $(wildcard $(if $(filter $(1),$(GAMES)),games/$(1)/*.c games/kit/*.c,examples/$(1)/*.c))
app_name = $(or $(NAME),$(NAME_$(1)),$(1))
app_api  = $(or $(API_MIN),$(if $(filter $(1),$(GAMES)),7,1))

all: $(foreach a,$(APPS),$(call app_file,$(a)))
games: $(foreach a,$(GAMES),$(call app_file,$(a)))

define app_rule
$(call app_file,$(1)): $(call app_src,$(1)) $(wildcard games/kit/*.h games/$(1)/*.h) crt0.c app.ld include/gilb_app.h tools/gilb_app.py
	@mkdir -p $(OUT)/$(1)
	$(CC) $(CFLAGS) -Igames/kit -DAPP_NAME='"$(call app_name,$(1))"' -DAPP_API_MIN=$(call app_api,$(1)) crt0.c $(call app_src,$(1)) $(LDFLAGS) -lgcc \
	  -Wl,-Map,$(OUT)/$(1)/$(1).map -o $(OUT)/$(1)/$(1).elf
	$(OBJCOPY) -O binary $(OUT)/$(1)/$(1).elf $(OUT)/$(1)/$(1).bin
	$(PYTHON) tools/gilb_app.py $(OUT)/$(1)/$(1).bin $$@
endef
$(foreach a,$(APPS),$(eval $(call app_rule,$(a))))

clean:
	rm -rf $(OUT)

.PHONY: all games clean
