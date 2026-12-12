# Build: make         -> SquishyLab.3dsx
#        make cia     -> SquishyLab.cia  (needs makerom + bannertool in PATH)
ifeq ($(strip $(DEVKITARM)),)
$(error Set DEVKITARM (install devkitPro: 3ds-dev))
endif
NAME    := SquishyLab
CC      := $(DEVKITARM)/bin/arm-none-eabi-gcc
ARCH    := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS  := -O2 -Wall -mword-relocations -ffunction-sections $(ARCH) -D__3DS__ \
           -I$(DEVKITPRO)/libctru/include
LDFLAGS := -specs=3dsx.specs $(ARCH) -L$(DEVKITPRO)/libctru/lib
LIBS    := -lcitro2d -lcitro3d -lctru -lm
TOOLS   := $(DEVKITPRO)/tools/bin

all: $(NAME).3dsx

$(NAME).elf: source/main.c
	$(CC) $(CFLAGS) $< $(LDFLAGS) $(LIBS) -o $@

meta/icon.icn: meta/icon.png
	bannertool makesmdh -s "Squishy Lab" -l "Satisfying squishy toys" -p "Squishy Lab" -i $< -o $@

meta/banner.bnr: meta/banner.png meta/banner.wav
	bannertool makebanner -i meta/banner.png -a meta/banner.wav -o $@

$(NAME).3dsx: $(NAME).elf meta/icon.icn
	$(TOOLS)/3dsxtool $< $@ --smdh=meta/icon.icn

cia: $(NAME).cia
$(NAME).cia: $(NAME).elf meta/icon.icn meta/banner.bnr
	makerom -f cia -o $@ -target t -exefslogo -elf $(NAME).elf -rsf meta/app.rsf \
	  -icon meta/icon.icn -banner meta/banner.bnr -major 1 -minor 0 -micro 0

clean:
	rm -f $(NAME).elf $(NAME).3dsx $(NAME).cia meta/icon.icn meta/banner.bnr
.PHONY: all cia clean
