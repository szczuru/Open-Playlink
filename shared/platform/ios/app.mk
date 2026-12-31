# Homebrew build of an iOS port, for sideloading, on a Mac with Xcode. Set before including it: TARGET (name of the file), NAME (of the
# program, no spaces), TITLE, FOLDER (of the app), ORIENTATIONS (Portrait or LandscapeLeft LandscapeRight) and PORT (folder with core/).
# The IPA is not signed: the tool that installs it signs it for the user's own account.
# It has no icon and no assets on purpose: byo-apk and the web page add them from the user's own APK.
# `make SDK=iphonesimulator app` builds it for the simulator.
SDK			?=	iphoneos
MINIMUM		:=	14.0
BUILD		:=	build-$(SDK)
HERE		:=	$(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
include $(HERE)/../sources.mk

ifeq ($(SDK),iphoneos)
TRIPLE		:=	arm64-apple-ios$(MINIMUM)
PLATFORM	:=	iPhoneOS
else
TRIPLE		:=	$(shell uname -m)-apple-ios$(MINIMUM)-simulator
PLATFORM	:=	iPhoneSimulator
endif

APP			:=	$(BUILD)/Payload/$(NAME).app
CXX			:=	xcrun -sdk $(SDK) clang++
OBJECTS		:=	$(addprefix $(BUILD)/,$(notdir $(SOURCES:.cpp=.o))) $(BUILD)/main.o $(BUILD)/ios_camera.o
FLAGS		:=	-target $(TRIPLE) -std=gnu++17 -O2 -DNDEBUG -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-parameter \
				-Wno-deprecated-declarations -MMD -MP
FRAMEWORKS	:=	$(addprefix -framework ,UIKit Foundation QuartzCore Metal AVFoundation AudioToolbox CoreGraphics CoreMotion CoreMedia CoreVideo)

.PHONY: all app clean

all: $(TARGET).ipa

app: $(APP)/$(NAME) $(APP)/Info.plist
	cp -R $(HERE)/en.lproj $(HERE)/pl.lproj $(APP)/

$(TARGET).ipa: app
	rm -f $@
	cd $(BUILD) && zip -qry ../$@ Payload

$(APP)/$(NAME): $(OBJECTS)
	mkdir -p $(APP)
	$(CXX) -target $(TRIPLE) -dead_strip -o $@ $^ $(FRAMEWORKS)
	xcrun -sdk $(SDK) strip -x $@

$(APP)/Info.plist: $(HERE)/Info.plist $(APP_ROOT)/app.json Makefile
	mkdir -p $(APP)
	sed -e 's/@VERSION@/$(VERSION)/; s/@PLATFORM@/$(PLATFORM)/; s/@MINIMUM@/$(MINIMUM)/; s/@TITLE@/$(subst ','\'',$(TITLE))/; s/@NAME@/$(NAME)/; s/@APP@/$(FOLDER)/' \
		-e 's:@ORIENTATIONS@:$(foreach o,$(ORIENTATIONS),<string>UIInterfaceOrientation$(o)</string>):' $< > $@
	plutil -lint $@

$(BUILD)/main.o: $(HERE)/main.mm | $(BUILD)
	$(CXX) $(FLAGS) -fobjc-arc -c $< -o $@

$(BUILD)/ios_camera.o: $(KIP)/platform/ios/ios_camera.mm | $(BUILD)
	$(CXX) $(FLAGS) -fobjc-arc -c $< -o $@

# Every object names its source, since files of different folders may be called the same.
$(foreach s,$(filter %.cpp,$(SOURCES)),$(eval $(BUILD)/$(notdir $(s:.cpp=.o)): $(s)))
$(BUILD)/%.o: | $(BUILD)
	$(CXX) $(FLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf build-* $(TARGET).ipa

$(OBJECTS:.o=.d): ;
-include $(OBJECTS:.o=.d)
