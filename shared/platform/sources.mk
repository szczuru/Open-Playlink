# The sources that every port in this folder structure is made of, besides the ones of its platform.
# Set by the port: PORT, the folder with core/; KIP_CORE, further parts of the "Knowledge is Power" core, if it needs them. Paths are relative to the folder of the port's Makefile.
SHARED		:=	$(dir $(lastword $(MAKEFILE_LIST)))..
APP_ROOT	:=	$(PORT)/..
KIP			:=	$(SHARED)/../apps/knowledge-is-power/port
SOURCES		:=	$(wildcard $(PORT)/core/*.cpp $(SHARED)/core/*.cpp $(SHARED)/platform/common/*.cpp) \
				$(KIP)/core/discovery.cpp $(KIP)/core/json.cpp $(KIP)/core/text.cpp $(KIP)/platform/common/bsd_udp.cpp \
				$(patsubst %,$(KIP)/core/%.cpp,$(KIP_CORE))
# In app.json.
VERSION		:=	$(shell sed -n 's/^  "version": "\([0-9.]*\)".*/\1/p' $(APP_ROOT)/app.json)
ifeq ($(strip $(VERSION)),)
$(error "No version in app.json")
endif
BUILD		?=	build
