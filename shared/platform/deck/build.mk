# A program for the Steam Deck (Linux, x86-64). Set before including it: TARGET (name of the file), SOURCES, DEFINES, BUILD.
# Needs g++ and the package libsdl2-dev. An older Linux makes a program that runs on more of them: the site uses Ubuntu 22.04.
DECK		:=	$(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
FONT		:=	$(DECK)/../../fonts/LiberationSans-Bold.ttf
SOURCES		+=	$(DECK)/main.cpp $(DECK)/keyboard.cpp
# cstddef: newer libraries bring size_t along by themselves.
# Objects have the name of their folder too: files of different folders may be called the same.
object		=	$(BUILD)/$(notdir $(patsubst %/,%,$(dir $1)))-$(notdir $(1:.cpp=.o))
OBJECTS		:=	$(foreach s,$(SOURCES),$(call object,$s))
CXX			:=	g++
SDL_CFLAGS	?=	$(shell pkg-config --cflags sdl2)
SDL_LIBS	?=	$(shell pkg-config --libs sdl2)
CXXFLAGS	:=	-std=gnu++17 -O2 -march=x86-64-v2 -DNDEBUG -DFONT='"$(FONT)"' $(DEFINES) $(SDL_CFLAGS) -Wall -Wextra -Wno-missing-field-initializers \
				-ffunction-sections -fdata-sections -pthread -include cstddef -MMD -MP

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) -s -pthread -static-libstdc++ -static-libgcc -Wl,--gc-sections -o $@ $^ $(SDL_LIBS) -lGL -ldl

$(foreach s,$(SOURCES),$(eval $(call object,$s): $s))
$(BUILD)/deck-keyboard.o: $(FONT)
$(BUILD)/%.o: | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $(firstword $(filter %.cpp,$^)) -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD) $(TARGET)

$(OBJECTS:.o=.d): ;
-include $(OBJECTS:.o=.d)
