# Homebrew build of a PS Vita port; needs VITASDK with the package libvita2d. Set before including it: TARGET (name of the file),
# TITLE, TITLE_ID and PORT (folder with core/).
# The VPK has no artwork and no assets on purpose: byo-apk and the web page add them from the user's own APK.
ifeq ($(strip $(VITASDK)),)
$(error "Please set VITASDK in your environment")
endif
HERE		:=	$(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
include $(HERE)/../sources.mk

# The system accepts only NN.NN, so 1.0 is 01.00 there.
VITA_VERSION	:=	$(shell echo "0$(VERSION)" | sed 's/\.\([0-9]\)$$/.0\1/; s/^0*\([0-9][0-9]\)\./\1./')
BIN			:=	$(VITASDK)/bin
CXX			:=	$(BIN)/arm-vita-eabi-g++
SOURCES		+=	$(HERE)/main.cpp
OBJECTS		:=	$(addprefix $(BUILD)/,$(notdir $(SOURCES:.cpp=.o)))
CXXFLAGS	:=	-std=gnu++17 -O3 -fno-math-errno -mcpu=cortex-a9 -mfpu=neon -ffunction-sections -DNDEBUG \
				-Wall -Wextra -Wno-missing-field-initializers -Wno-psabi -fno-rtti -fno-exceptions -MMD -MP
LIBS		:=	-lvita2d -lfreetype -lpng16 -ljpeg -lz -lbz2 -lm \
				-lSceDisplay_stub -lSceGxm_stub -lSceSysmodule_stub -lSceCommonDialog_stub -lScePgf_stub -lScePvf_stub \
				-lSceCtrl_stub -lSceMotion_stub -lSceCamera_stub -lSceTouch_stub -lSceAudio_stub -lSceAppUtil_stub -lSceAppMgr_stub \
				-lSceNet_stub -lSceNetCtl_stub -lScePower_stub

.PHONY: all clean FORCE

all: $(TARGET).vpk

$(TARGET).vpk: $(BUILD)/eboot.bin $(BUILD)/param.sfo
	"$(BIN)/vita-pack-vpk" -s $(BUILD)/param.sfo -b $(BUILD)/eboot.bin $@

# ATTRIBUTE2=12: extended memory mode, for the pictures of the game
$(BUILD)/param.sfo: FORCE | $(BUILD)
	@echo "$(VITA_VERSION)" | grep -Eqx '[0-9]{2}\.[0-9]{2}' || { echo "$(VITA_VERSION) must look like 01.23"; exit 1; }
	"$(BIN)/vita-mksfoex" -s APP_VER=$(VITA_VERSION) -s TITLE_ID=$(TITLE_ID) -d ATTRIBUTE2=12 "$(TITLE)" $@

$(BUILD)/eboot.bin: $(BUILD)/$(TARGET).elf
	"$(BIN)/vita-elf-create" $< $(BUILD)/$(TARGET).velf
	"$(BIN)/vita-make-fself" -c $(BUILD)/$(TARGET).velf $@

$(BUILD)/$(TARGET).elf: $(OBJECTS)
	"$(CXX)" -Wl,-q -Wl,--gc-sections -o $@ $^ $(LIBS)

# Every object names its source, since files of different folders may be called the same.
$(foreach s,$(filter %.cpp,$(SOURCES)),$(eval $(BUILD)/$(notdir $(s:.cpp=.o)): $(s)))
$(BUILD)/%.o: | $(BUILD)
	"$(CXX)" $(CXXFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD) $(TARGET).vpk

$(OBJECTS:.o=.d): ;
-include $(OBJECTS:.o=.d)
