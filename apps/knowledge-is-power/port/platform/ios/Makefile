# Homebrew build of the iOS port, for sideloading. Run `make` here on a Mac with Xcode.
# The IPA is not signed: the tool that installs it signs it for the user's own account.
# It has no icon and no assets on purpose: byo-apk and the web page add them from the user's own APK.
# `make SDK=iphonesimulator` builds build-iphonesimulator/KnowledgeIsPower.app for the simulator.
SDK		?=	iphoneos
MINIMUM		:=	14.0
# `make EDITION=decades` builds the sequel, "Knowledge is Power: Decades".
ifeq ($(EDITION),decades)
NAME		:=	KnowledgeIsPowerDecades
TITLE		:=	KIP: Decades
APP_FOLDER	:=	knowledge-is-power-decades
IPA		:=	decades.ipa
DEFINES		:=	-DKIP_DECADES
else
NAME		:=	KnowledgeIsPower
TITLE		:=	Knowledge is Power
APP_FOLDER	:=	knowledge-is-power
IPA		:=	kip.ipa
endif
VERSION		:=	$(shell sed -n 's/^  "version": "\([0-9.]*\)".*/\1/p' ../../../../$(APP_FOLDER)/app.json)
ifeq ($(strip $(VERSION)),)
$(error "No version in app.json")
endif

ifeq ($(SDK),iphoneos)
TARGET		:=	arm64-apple-ios$(MINIMUM)
PLATFORM	:=	iPhoneOS
else
TARGET		:=	$(shell uname -m)-apple-ios$(MINIMUM)-simulator
PLATFORM	:=	iPhoneSimulator
endif

BUILD		:=	build-$(SDK)$(addprefix -,$(EDITION))
APP		:=	$(BUILD)/Payload/$(NAME).app
CXX		:=	xcrun -sdk $(SDK) clang++
SOURCES		:=	$(wildcard *.mm ../common/*.cpp ../../core/*.cpp)
OBJECTS		:=	$(addprefix $(BUILD)/,$(addsuffix .o,$(notdir $(SOURCES))))
VPATH		:=	. ../common ../../core
FLAGS		:=	-target $(TARGET) -std=gnu++17 -O2 -DNDEBUG -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-parameter \
			-Wno-deprecated-declarations -MMD -MP $(DEFINES)
FRAMEWORKS	:=	$(addprefix -framework ,UIKit Foundation QuartzCore Metal AVFoundation AudioToolbox CoreMedia CoreVideo CoreGraphics)

.PHONY: all app clean

all: $(IPA)

app: $(APP)/$(NAME) $(APP)/Info.plist
	cp -R en.lproj pl.lproj $(APP)/

ifeq ($(SDK),iphoneos)
$(IPA): app
	rm -f $@
	cd $(BUILD) && zip -qry ../$@ Payload
else
$(IPA): app
endif

$(APP)/$(NAME): $(OBJECTS)
	mkdir -p $(APP)
	$(CXX) -target $(TARGET) -dead_strip -o $@ $^ $(FRAMEWORKS)
	xcrun -sdk $(SDK) strip -x $@

$(APP)/Info.plist: Info.plist ../../../../$(APP_FOLDER)/app.json
	mkdir -p $(APP)
	sed -e 's/@VERSION@/$(VERSION)/; s/@PLATFORM@/$(PLATFORM)/; s/@MINIMUM@/$(MINIMUM)/; s/@TITLE@/$(TITLE)/; s/@NAME@/$(NAME)/; s/@APP@/$(APP_FOLDER)/' $< > $@
	plutil -lint $@

$(BUILD)/%.mm.o: %.mm | $(BUILD)
	$(CXX) $(FLAGS) -fobjc-arc -c $< -o $@

$(BUILD)/%.cpp.o: %.cpp | $(BUILD)
	$(CXX) $(FLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf build-* kip.ipa decades.ipa

-include $(OBJECTS:.o=.d)
