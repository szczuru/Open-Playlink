# The program for the Steam Deck of a port. Set before including it: TARGET (name of the file) and PORT (folder with core/).
HERE		:=	$(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
include $(HERE)/../sources.mk
SOURCES		+=	$(HERE)/front.cpp
include $(HERE)/build.mk
