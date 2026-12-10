#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

TARGET		:=	RobberMan
BUILD		:=	build
SOURCES		:=	source
DATA		:=
INCLUDES	:=	source

APP_TITLE	:=	Gatekeep Robber Man
APP_DESCRIPTION	:=	Sneak, steal, slam gates on cops
APP_AUTHOR	:=	Robber Man fan port
ICON		:=	assets/icon.png

CIA_RSF		:=	$(TOPDIR)/assets/app.rsf
CIA_BANNER	:=	$(TOPDIR)/assets/banner.png
CIA_AUDIO	:=	$(TOPDIR)/assets/banner.wav
MAKEROM		?=	makerom
BANNERTOOL	?=	bannertool

ARCH	:=	-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS	:=	-g -Wall -O2 -mword-relocations -ffunction-sections $(ARCH)
CFLAGS	+=	$(INCLUDE) -D__3DS__
CXXFLAGS	:= $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++11
ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
LIBS	:= -lcitro2d -lcitro3d -lctru -lm
LIBDIRS	:= $(CTRULIB)

ifneq ($(BUILD),$(notdir $(CURDIR)))

# artwork: gfx/*.t3s -> romfs/gfx/*.t3x (rendered from the original game by tools/render_art.js)
T3S	:=	$(wildcard gfx/*.t3s)
T3X	:=	$(patsubst gfx/%.t3s,romfs/gfx/%.t3x,$(T3S))

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)
export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export LD	:=	$(CC)
export OFILES_SOURCES	:=	$(CFILES:.c=.o)
export OFILES	:=	$(OFILES_SOURCES)
export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)
export APP_ICON := $(TOPDIR)/$(ICON)
export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh --romfs=$(CURDIR)/romfs
export APP_ROMFS := $(CURDIR)/romfs

.PHONY: all clean

all: $(T3X) $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile all

romfs/gfx/%.t3x: gfx/%.t3s
	@mkdir -p romfs/gfx
	@tex3ds -i $< -o $@

$(BUILD):
	@mkdir -p $@

clean:
	@rm -fr $(BUILD) romfs $(TARGET).3dsx $(TARGET).smdh $(TARGET).elf $(TARGET).cia

else

.PHONY: all
all: $(OUTPUT).3dsx $(OUTPUT).cia

$(OUTPUT).3dsx	:	$(OUTPUT).elf $(OUTPUT).smdh
$(OUTPUT).elf	:	$(OFILES)

banner.bnr: $(CIA_BANNER) $(CIA_AUDIO)
	@$(BANNERTOOL) makebanner -i $(CIA_BANNER) -a $(CIA_AUDIO) -o $@
icon.icn: $(APP_ICON)
	@$(BANNERTOOL) makesmdh -s "$(APP_TITLE)" -l "$(APP_DESCRIPTION)" -p "$(APP_AUTHOR)" -i $(APP_ICON) -o $@
$(OUTPUT).cia: $(OUTPUT).elf banner.bnr icon.icn $(CIA_RSF)
	@$(MAKEROM) -f cia -o $@ -rsf $(CIA_RSF) -DAPP_ROMFS=$(APP_ROMFS) -target t -elf $< -icon icon.icn -banner banner.bnr -exefslogo
	@echo built ... $(notdir $@)

-include $(DEPSDIR)/*.d

endif
