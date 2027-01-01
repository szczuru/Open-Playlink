# Homebrew build of the New Nintendo 3DS port. Run `make` here with devkitARM, libctru and citro3d from devkitPro.
# The 3DSX has no artwork and no assets on purpose: byo-apk and the web page add them from the user's own APK.
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment")
endif

TARGET		?=	kip
BUILD		?=	build
DEFINES		?=
TITLE		:=	Knowledge is Power
APP_FOLDER	:=	knowledge-is-power
VERSION		:=	$(shell sed -n 's/^  "version": "\([0-9.]*\)".*/\1/p' ../../../../$(APP_FOLDER)/app.json)

include $(DEVKITARM)/3ds_rules
CTRULIB		?=	$(DEVKITPRO)/libctru

SOURCES		:=	$(wildcard *.cpp ../common/*.cpp ../../core/*.cpp)
OBJECTS		:=	$(addprefix $(BUILD)/,$(notdir $(SOURCES:.cpp=.o))) $(BUILD)/shader.shbin.o
VPATH		:=	. ../common ../../core

ARCH		:=	-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CXXFLAGS	:=	-std=gnu++17 -O3 -fno-math-errno $(ARCH) -mword-relocations -ffunction-sections -fdata-sections -D__3DS__ -DNDEBUG $(DEFINES) \
			-Wall -Wextra -Wno-missing-field-initializers -Wno-psabi -fno-rtti -fno-exceptions -MMD -MP -I$(CTRULIB)/include -I$(BUILD)
LDFLAGS		:=	-specs=3dsx.specs $(ARCH) -Wl,--gc-sections
LIBS		:=	-L$(CTRULIB)/lib -lcitro3d -lctru -lm

.PHONY: all clean
all: $(TARGET).3dsx

$(TARGET).3dsx: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).smdh
	3dsxtool $< $@ --smdh=$(BUILD)/$(TARGET).smdh

$(BUILD)/$(TARGET).smdh: | $(BUILD)
	smdhtool --create "$(TITLE)" "Open PlayLink $(VERSION)" "Open PlayLink" $(CTRULIB)/default_icon.png $@

$(BUILD)/$(TARGET).elf: $(OBJECTS)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LIBS)

$(BUILD)/%.o: %.cpp $(BUILD)/shader_shbin.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/shader.shbin: shader.v.pica | $(BUILD)
	picasso -o $@ $<

$(BUILD)/shader_shbin.h $(BUILD)/shader.shbin.o &: $(BUILD)/shader.shbin
	bin2s -a 4 -H $(BUILD)/shader_shbin.h $< | $(CC) $(ARCH) -x assembler-with-cpp -c - -o $(BUILD)/shader.shbin.o

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD) $(TARGET).3dsx

-include $(OBJECTS:.o=.d)
