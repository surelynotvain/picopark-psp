TARGET := picopark
GEN := build/gen
OBJS := src/main.o src/world.o src/puzzle.o src/render.o $(GEN)/ppdata.o

# Vain's C Portable Engine 3.0 (the modules in vcpe/src)
VCPE ?= vcpe
VCPE_MODULES := vcpe_sys vcpe_pak vcpe_audio vcpe_test vcpe_gfx vcpe_3d vcpe_font
OBJS += $(addprefix vcpe_obj/,$(addsuffix .o,$(VCPE_MODULES)))

INCDIR := src $(GEN) $(VCPE)/src
CFLAGS := -O2 -G0 -Wall -Wextra -Wno-unused-parameter -ffast-math -fno-strict-aliasing -MMD -MP
ASFLAGS := $(CFLAGS)
LIBS := -lpspgum -lpspgu -lpspaudio -lpspctrl -lpsppower -lm

BUILD_PRX := 1
PSP_FW_VERSION := 660
PSP_LARGE_MEMORY := 1
EXTRA_TARGETS := EBOOT.PBP
PSP_EBOOT_TITLE := PICO PARK
PSP_EBOOT_ICON := xmb/icon0.png
PSP_EBOOT_ICON1 := xmb/icon1.pmf
PSP_EBOOT_PIC1 := xmb/pic1.png
PSP_EBOOT_SND0 := xmb/snd0.at3

PSPSDK ?= $(shell psp-config --pspsdk-path 2>/dev/null)
include $(PSPSDK)/lib/build.mak

vcpe_obj/%.o: $(VCPE)/src/%.c
	@mkdir -p vcpe_obj
	$(CC) $(CFLAGS) -c -o $@ $<

-include $(OBJS:.o=.d)
EXTRA_CLEAN += $(OBJS:.o=.d)

EBOOT.PBP: $(PSP_EBOOT_ICON) $(PSP_EBOOT_ICON1) $(PSP_EBOOT_PIC1) $(PSP_EBOOT_SND0)
