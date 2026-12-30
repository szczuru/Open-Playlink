# Homebrew build of a Switch port. Set before including it: TARGET (name of the file), TITLE and PORT (folder with core/).
# No icon is set on purpose: the project contains no artwork of the games. byo-apk and the web page add the one from the user's APK.
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif
HERE		:=	$(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
include $(HERE)/../sources.mk

SOURCES		+=	$(HERE)/main.cpp
OBJECTS		:=	$(addprefix $(BUILD)/,$(notdir $(SOURCES:.cpp=.o)))
CXX			:=	$(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-g++
TOOLS		:=	$(DEVKITPRO)/tools/bin
ARCH		:=	-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CXXFLAGS	:=	$(ARCH) -g -O2 -std=gnu++17 -ffunction-sections -fdata-sections -DNDEBUG -D__SWITCH__ -I$(DEVKITPRO)/libnx/include \
				-Wall -Wextra -Wno-missing-field-initializers -fno-rtti -fno-exceptions -MMD -MP

.PHONY: all clean

all: $(TARGET).nro

$(TARGET).nro: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).nacp
	"$(TOOLS)/elf2nro" $< $@ --nacp=$(BUILD)/$(TARGET).nacp

$(BUILD)/$(TARGET).nacp: $(APP_ROOT)/app.json Makefile | $(BUILD)
	"$(TOOLS)/nacptool" --create "$(TITLE)" "Open-Playlink" "$(VERSION)" $@

$(BUILD)/$(TARGET).elf: $(OBJECTS)
	"$(CXX)" -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,--gc-sections -o $@ $^ -L$(DEVKITPRO)/libnx/lib -lnx

# Every object names its source, since files of different folders may be called the same.
$(foreach s,$(filter %.cpp,$(SOURCES)),$(eval $(BUILD)/$(notdir $(s:.cpp=.o)): $(s)))
$(BUILD)/%.o: | $(BUILD)
	"$(CXX)" $(CXXFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD) $(TARGET).nro

$(OBJECTS:.o=.d): ;
-include $(OBJECTS:.o=.d)
