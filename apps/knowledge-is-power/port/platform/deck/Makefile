# For the Steam Deck. Run `make` here on Linux.
# `make EDITION=decades` builds the sequel, "Knowledge is Power: Decades".
ifeq ($(EDITION),decades)
TARGET		:=	decades
BUILD		:=	build-decades
DEFINES		:=	-DKIP_DECADES
else
TARGET		:=	kip
BUILD		:=	build
endif
SHARED		:=	../../../../../shared
SOURCES		:=	front.cpp $(wildcard ../common/*.cpp ../../core/*.cpp)
include $(SHARED)/platform/deck/build.mk
