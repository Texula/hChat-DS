#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

include $(DEVKITARM)/ds_rules

#---------------------------------------------------------------------------------
TARGET		:=	$(shell basename $(CURDIR))

export GAME_TITLE      := hChat-DS
export GAME_SUBTITLE1  := Hreniuc Chat Client
export GAME_SUBTITLE2  := for the Nintendo DS
export GAME_AUTHOR     := texula
export GAME_ICON     := ../icon.bmp

BUILD		:=	build
SOURCES		:=	source
DATA		:=	data
GRAPHICS	:=	graphics
AUDIO		:=	audio
INCLUDES	:=	include

#---------------------------------------------------------------------------------
ARCH	:=	-march=armv5te -mtune=arm946e-s -mthumb

CFLAGS	:=	-g -Wall -O2 -ffunction-sections -fdata-sections $(ARCH)
CFLAGS	+=	$(INCLUDE) -DARM9
CXXFLAGS	:= $(CFLAGS) -fno-rtti -fno-exceptions
ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-specs=ds_arm9.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

#---------------------------------------------------------------------------------
LIBS	:= 	-ldswifi9 -lmm9 -lfat -lnds9
LIBDIRS	:=	$(LIBNDS)

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
					$(foreach dir,$(DATA),$(CURDIR)/$(dir)) \
					$(foreach dir,$(GRAPHICS),$(CURDIR)/$(dir)) \
					$(foreach dir,$(AUDIO),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))
PNGFILES	:=	$(sort $(foreach dir,$(GRAPHICS),$(notdir $(wildcard $(dir)/*.png))))
export AUDIOFILES := $(sort $(foreach dir,$(AUDIO),$(wildcard $(CURDIR)/$(dir)/*.wav) $(wildcard $(CURDIR)/$(dir)/*.mod)))

ifeq ($(strip $(CPPFILES)),)
	export LD	:=	$(CC)
else
	export LD	:=	$(CXX)
endif

export GFXOFILES := $(PNGFILES:.png=.o)
export GFXHDRS   := $(PNGFILES:.png=.h)

ifeq ($(strip $(AUDIOFILES)),)
	export SOUNDBANK_O :=
	export SOUNDBANK_H :=
else
	export SOUNDBANK_O := soundbank.bin.o
	export SOUNDBANK_H := soundbank.h soundbank_bin.h
endif

export OFILES	:=	$(addsuffix .o,$(BINFILES)) \
			$(SOUNDBANK_O) \
			$(GFXOFILES) \
			$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean

#---------------------------------------------------------------------------------
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).nds

#---------------------------------------------------------------------------------
else

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).nds	: 	$(OUTPUT).elf
$(OUTPUT).elf	:	$(OFILES)

# Ensure generated grit & Maxmod headers exist before compiling C++ sources
$(filter %.o,$(OFILES)) : | $(GFXHDRS) $(SOUNDBANK_H)

#---------------------------------------------------------------------------------
%.s %.h : %.png %.grit
#---------------------------------------------------------------------------------
	@echo grit $(notdir $<)
	@grit $< -fts -ff $(word 2,$^) -o$*

%.o : %.s
	@$(CC) -x assembler-with-cpp $(CPPFLAGS) $(ASFLAGS) -c $< -o $@

#---------------------------------------------------------------------------------
soundbank.bin soundbank.h : $(AUDIOFILES)
#---------------------------------------------------------------------------------
	@echo mmutil soundbank.bin
	@mmutil -d $^ -osoundbank.bin -hsoundbank.h

soundbank.bin.o soundbank_bin.h : soundbank.bin
	@echo soundbank.bin
	$(bin2o)

#---------------------------------------------------------------------------------
%.bin.o	:	%.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	$(bin2o)

-include $(DEPSDIR)/*.d

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
