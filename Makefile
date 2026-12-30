#-------------------------------------------------------------------------------
.SUFFIXES:
#-------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR ?= $(CURDIR)

include $(DEVKITPRO)/wut/share/wut_rules

#-------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# DATA is a list of directories containing data files
# INCLUDES is a list of directories containing header files
#-------------------------------------------------------------------------------
TARGET		:=	men
BUILD		:=	build
SOURCES		:=	src \
				src/fs \
				src/game \
				src/gui \
				src/menu \
				src/resources \
				src/system \
				src/utils \
				src/video
DATA		:=	data \
				data/images \
				data/sounds \
				data/fonts
INCLUDES	:=	src

#-------------------------------------------------------------------------------
# options for code generation
#-------------------------------------------------------------------------------
CFLAGS	:=	-g -Wall -O2 -ffunction-sections \
			$(MACHDEP)

CFLAGS	+=	$(INCLUDE) -D__WIIU__ -D__WUT__

# Release builds supply a validated tag through the build environment.
ifneq ($(strip $(LAUNCHIINE_TAG)),)
CFLAGS += -DLAUNCHIINE_VERSION='"$(LAUNCHIINE_TAG)"'
endif

# make VERBOSE=1: log every title, texture and a render heartbeat (for hunting freezes)
ifeq ($(VERBOSE),1)
CFLAGS	+=	-DVERBOSE_LOG
endif

# Synthetic menu workload for the isolated Cemu test profile only. Never
# reuse test objects or leave a test executable at the release path.
ifeq ($(CEMU_STRESS),1)
ifneq ($(strip $(LAUNCHIINE_TAG)),)
$(error CEMU_STRESS cannot be used for a release)
endif
TARGET := cemu-stress
BUILD := build-cemu-stress
CFLAGS += -DLAUNCHIINE_CEMU_STRESS
endif

ifeq ($(CEMU_USB),1)
ifneq ($(strip $(LAUNCHIINE_TAG)),)
$(error CEMU_USB cannot be used for a release)
endif
ifeq ($(CEMU_STRESS),1)
$(error Choose one Cemu test profile)
endif
TARGET := cemu-usb
BUILD := build-cemu-usb
CFLAGS += -DLAUNCHIINE_CEMU_STRESS -DLAUNCHIINE_CEMU_USB
endif

ifeq ($(CEMU_LIFECYCLE),1)
ifneq ($(strip $(LAUNCHIINE_TAG)),)
$(error CEMU_LIFECYCLE cannot be used for a release)
endif
ifneq ($(filter 1,$(CEMU_STRESS) $(CEMU_USB)),)
$(error Choose one Cemu test profile)
endif
TARGET := cemu-lifecycle
BUILD := build-cemu-lifecycle
CFLAGS += -DLAUNCHIINE_CEMU_STRESS -DLAUNCHIINE_CEMU_LIFECYCLE
endif

ifeq ($(CEMU_LIBRARY),1)
ifneq ($(strip $(LAUNCHIINE_TAG)),)
$(error CEMU_LIBRARY cannot be used for a release)
endif
ifneq ($(filter 1,$(CEMU_STRESS) $(CEMU_USB) $(CEMU_LIFECYCLE)),)
$(error Choose one Cemu test profile)
endif
TARGET := cemu-library
BUILD := build-cemu-library
CFLAGS += -DLAUNCHIINE_CEMU_STRESS -DLAUNCHIINE_CEMU_LIBRARY
endif

CXXFLAGS	:= $(CFLAGS)

ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-g $(ARCH) $(RPXSPECS) -Wl,-Map,$(notdir $*.map)

# Guard the libgui audio callback until its singleton has been published.
LDFLAGS += -Wl,--wrap=AXRegisterAppFrameCallback -Wl,--wrap=AXQuit
# Bound libgui 20220109 stereo reads and smooth the bundled music at EOF.
LDFLAGS += -Wl,--wrap=_ZN12SoundDecoder6DecodeEv
# Observe GamePad battery without consuming a second input sample.
LDFLAGS += -Wl,--wrap=VPADRead
ifeq ($(CEMU_USB),1)
LDFLAGS += -Wl,--wrap=MCP_TitleList -Wl,--wrap=MCP_DeviceList
endif

LIBS	:=  -lgui -lfreetype -lgd -lpng -ljpeg -lz -lmad -lvorbisidec -logg -lbz2 -lwut 

#-------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level
# containing include and lib
#-------------------------------------------------------------------------------
LIBDIRS	:= $(PORTLIBS) $(WUT_ROOT) $(WUT_ROOT)/usr

#-------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#-------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#-------------------------------------------------------------------------------
FILELIST	:=	$(shell bash ./filelist.sh || echo failed)
ifneq ($(strip $(FILELIST)),)
$(error Cannot generate embedded resource table)
endif
export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
			$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

#-------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#-------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
#-------------------------------------------------------------------------------
	export LD	:=	$(CC)
#-------------------------------------------------------------------------------
else
#-------------------------------------------------------------------------------
	export LD	:=	$(CXX)
#-------------------------------------------------------------------------------
endif
#-------------------------------------------------------------------------------

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))
export OFILES_SRC	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export OFILES 	:=	$(OFILES_BIN) $(OFILES_SRC)
export HFILES_BIN	:=	$(addsuffix .h,$(subst .,_,$(BINFILES)))

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(BUILD) -I$(PORTLIBS_PATH)/ppc/include/freetype2

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean all

#-------------------------------------------------------------------------------
all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

#-------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).rpx $(TARGET).elf

#-------------------------------------------------------------------------------
else
.PHONY:	all

DEPENDS	:=	$(OFILES:.o=.d)

#-------------------------------------------------------------------------------
# main targets
#-------------------------------------------------------------------------------
all	:	$(OUTPUT).rpx

$(OUTPUT).rpx	:	$(OUTPUT).elf
$(OUTPUT).elf	:	$(OFILES)

$(OFILES_SRC)	: $(HFILES_BIN)

#-------------------------------------------------------------------------------
# you need a rule like this for each extension you use as binary data
#-------------------------------------------------------------------------------
%.bin.o	%_bin.h :	%.bin
	@echo $(notdir $<)
	@$(bin2o)

%.png.o	%_png.h :	%.png
	@echo $(notdir $<)
	@$(bin2o)
	
%.jpg.o	%_jpg.h :	%.jpg
	@echo $(notdir $<)
	@$(bin2o)
	
%.ogg.o	%_ogg.h :	%.ogg
	@echo $(notdir $<)
	@$(bin2o)	
	
%.mp3.o	%_mp3.h :	%.mp3
	@echo $(notdir $<)
	@$(bin2o)	

%.wav.o	%_wav.h :	%.wav
	@echo $(notdir $<)
	@$(bin2o)
	
%.txt.o	%_txt.h :	%.txt
	@echo $(notdir $<)
	@$(bin2o)

%.ttf.o	%_ttf.h :	%.ttf
	@echo $(notdir $<)
	@$(bin2o)	
	

-include $(DEPENDS)

#-------------------------------------------------------------------------------
endif
#-------------------------------------------------------------------------------
