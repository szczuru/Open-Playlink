# Homebrew build of the PS Vita port. Run `make` here with VITASDK set; needs the package libvita2d.
# The VPK has no artwork and no assets on purpose: byo-apk and the web page add them from the user's own APK.
ifeq ($(strip $(VITASDK)),)
$(error "Please set VITASDK in your environment")
endif

# `make EDITION=decades` builds the sequel, "Knowledge is Power: Decades".
ifeq ($(EDITION),decades)
TARGET		:=	decades
BUILD		:=	build-decades
TITLE		:=	Knowledge is Power: Decades
TITLE_ID	:=	OPLK00002
APP_FOLDER	:=	knowledge-is-power-decades
DEFINES		:=	-DKIP_DECADES
else
TARGET		:=	kip
BUILD		:=	build
TITLE		:=	Knowledge is Power
TITLE_ID	:=	OPLK00001
APP_FOLDER	:=	knowledge-is-power
endif
# The version is in app.json. The system accepts only NN.NN, so 1.0 is 01.00 there.
VITA_VERSION	?=	$(shell sed -n 's/^  "version": "\([0-9]*\)\.\([0-9]*\)".*/0\1.0\2/p' ../../../../$(APP_FOLDER)/app.json | sed 's/0*\([0-9][0-9]\)\.0*\([0-9][0-9]\)$$/\1.\2/')

BIN		:=	$(VITASDK)/bin
CXX		:=	$(BIN)/arm-vita-eabi-g++
SOURCES		:=	$(wildcard *.cpp ../common/*.cpp ../../core/*.cpp)
OBJECTS		:=	$(addprefix $(BUILD)/,$(notdir $(SOURCES:.cpp=.o)))
VPATH		:=	. ../common ../../core

CXXFLAGS	:=	-std=gnu++17 -O3 -fno-math-errno -mcpu=cortex-a9 -mfpu=neon -ffunction-sections -DNDEBUG \
			-Wall -Wextra -Wno-missing-field-initializers -Wno-psabi -fno-rtti -fno-exceptions -MMD -MP $(DEFINES)
LIBS		:=	-lvita2d -lfreetype -lpng16 -ljpeg -lz -lbz2 -lm \
			-lSceDisplay_stub -lSceGxm_stub -lSceSysmodule_stub -lSceCommonDialog_stub -lScePgf_stub -lScePvf_stub \
			-lSceCamera_stub -lSceCtrl_stub -lSceTouch_stub -lSceAudio_stub -lSceAppUtil_stub -lSceAppMgr_stub \
			-lSceNet_stub -lSceNetCtl_stub -lScePower_stub

.PHONY: all clean FORCE

all: $(TARGET).vpk

$(TARGET).vpk: $(BUILD)/eboot.bin $(BUILD)/param.sfo
	"$(BIN)/vita-pack-vpk" -s $(BUILD)/param.sfo -b $(BUILD)/eboot.bin $@

# ATTRIBUTE2=12: extended memory mode, for the pictures of the game
$(BUILD)/param.sfo: FORCE | $(BUILD)
	@echo "$(VITA_VERSION)" | grep -Eqx '[0-9]{2}\.[0-9]{2}' || { echo "VITA_VERSION must look like 01.23"; exit 1; }
	"$(BIN)/vita-mksfoex" -s APP_VER=$(VITA_VERSION) -s TITLE_ID=$(TITLE_ID) -d ATTRIBUTE2=12 "$(TITLE)" $@

$(BUILD)/eboot.bin: $(BUILD)/$(TARGET).elf
	"$(BIN)/vita-elf-create" $< $(BUILD)/$(TARGET).velf
	"$(BIN)/vita-make-fself" -c $(BUILD)/$(TARGET).velf $@

$(BUILD)/$(TARGET).elf: $(OBJECTS)
	"$(CXX)" -Wl,-q -Wl,--gc-sections -o $@ $^ $(LIBS)

$(BUILD)/%.o: %.cpp | $(BUILD)
	"$(CXX)" $(CXXFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD) $(TARGET).vpk

-include $(OBJECTS:.o=.d)
