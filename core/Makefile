# FBA-PS2 - nucleo FB Alpha 0.2.97.44 (base libretro/fbalpha)
# Necesita el entorno ps2dev (PS2DEV, PS2SDK y el PATH de las herramientas)
CC  = mips64r5900el-ps2-elf-gcc
CXX = mips64r5900el-ps2-elf-g++
AR  = mips64r5900el-ps2-elf-ar

S = src
D = $(S)/burn/drv
# Una libreria por familia: cada una acaba en su propio ELF
FAMILIES = clasicos konami cps1 sega taito dataeast irem toaplan cave psikyo varios atari
DIRS_clasicos = $(D)/pre90s $(D)/galaxian
DIRS_konami   = $(D)/konami
DIRS_cps1     = $(D)/capcom
DIRS_sega     = $(D)/sega
DIRS_taito    = $(D)/taito
DIRS_dataeast = $(D)/dataeast
DIRS_irem     = $(D)/irem
DIRS_toaplan  = $(D)/toaplan
DIRS_cave     = $(D)/cave
DIRS_psikyo   = $(D)/psikyo
DIRS_varios   = $(D)/pst90s
DIRS_atari    = $(D)/atari
ALLDRVDIRS = $(foreach f,$(FAMILIES),$(DIRS_$(f)))

CPUDIRS = $(S)/cpu $(S)/cpu/z80 $(S)/cpu/m68k $(S)/cpu/m6502 $(S)/cpu/m6800 $(S)/cpu/m6805 $(S)/cpu/m6809 \
	$(S)/cpu/hd6309 $(S)/cpu/konami $(S)/cpu/s2650 $(S)/cpu/i8039 $(S)/cpu/i8x41 $(S)/cpu/i8051 $(S)/cpu/nec \
	$(S)/cpu/h6280 $(S)/cpu/upd7810 $(S)/cpu/z180 $(S)/cpu/tlcs90 $(S)/cpu/pic16c5x $(S)/cpu/tms32010 $(S)/cpu/upd7725 $(S)/cpu/arm $(S)/cpu/arm7 $(S)/cpu/sh2 $(S)/cpu/v60
BURNDIRS = $(S)/burn $(S)/burn/devices $(S)/burn/snd

BLACKLIST = $(shell cat blacklist.txt) $(S)/cpu/c68000_intf.cpp \
	$(S)/cpu/mips3_intf.cpp $(S)/cpu/tms34010_intf.cpp $(S)/cpu/adsp2100_intf.cpp
# piezas de otras familias que usan los clasicos: van en la parte comun
EXTRA_SRC = $(D)/dataeast/decobac06.cpp $(D)/dataeast/deco146.cpp $(D)/sega/mc8123.cpp $(D)/dataeast/deco16ic.cpp \
	$(D)/taito/taito_m68705.cpp $(D)/irem/irem_sound.cpp \
	ps2/extra/lowpass2.cpp ps2/extra/ps2_gfxinplace.cpp ps2/extra/cps2_vol_stub.cpp ps2/extra/ps2_gslist.cpp ps2/ps2_glue.cpp

# los ficheros de apoyo de los drivers (chips de video, sonido, protecciones...) que no son
# d_*.cpp van en la parte comun: el enlazador solo mete en cada ELF los que use
DRV_HELPERS = $(filter-out $(foreach d,$(ALLDRVDIRS),$(d)/d_%),$(foreach d,$(ALLDRVDIRS),$(wildcard $(d)/*.cpp) $(wildcard $(d)/*.c)))
COMMON_C   = $(filter-out $(BLACKLIST),$(filter %.c,$(DRV_HELPERS)) $(foreach d,$(BURNDIRS) $(CPUDIRS),$(wildcard $(d)/*.c))) ps2/c68k/c68k_ps2.c
COMMON_CXX = $(sort $(filter-out $(BLACKLIST) $(S)/burn/burn.cpp,$(filter %.cpp,$(DRV_HELPERS)) $(foreach d,$(BURNDIRS) $(CPUDIRS),$(wildcard $(d)/*.cpp))) $(EXTRA_SRC))
COMMON_OBJS = $(patsubst %,obj/%.o,$(basename $(COMMON_C) $(COMMON_CXX)))

fam_src  = $(filter-out $(BLACKLIST) $(EXTRA_SRC),$(foreach d,$(DIRS_$(1)),$(wildcard $(d)/d_*.cpp)))
fam_objs = $(patsubst %,obj/%.o,$(basename $(call fam_src,$(1)))) obj/fam/$(1)/burn.o
fam_drv  = $(filter-out $(BLACKLIST),$(foreach d,$(DIRS_$(1)),$(wildcard $(d)/d_*.cpp)))

INCS = -Ips2 -Ips2/extra -I$(S)/burn -I$(S)/burn/snd -I$(S)/burn/devices -I$(S)/cpu $(foreach d,$(CPUDIRS) $(ALLDRVDIRS),-I$(d)) \
	-Igenerated -I$(S)/dep/generated -I$(S)/burner -I$(S)/intf -I$(S)/intf/audio
DEFS = -DLSB_FIRST -DUSE_SPEEDHACKS -DBUILD_PS2 -DINLINE="static inline" -DSH2_INLINE="static inline" -D__cdecl= -D__fastcall=
OPT = -O2 -G0 -fomit-frame-pointer -fno-strict-aliasing -fwrapv -fno-aggressive-loop-optimizations -fno-delete-null-pointer-checks -fsigned-char -w
CFLAGS = $(OPT) $(DEFS) $(INCS) -std=gnu99
CXXFLAGS = $(OPT) $(DEFS) $(INCS) -std=gnu++98 -fno-exceptions -fno-rtti -fpermissive

all: libfbacommon.a $(foreach f,$(FAMILIES),libfba_$(f).a)

libfbacommon.a: $(COMMON_OBJS)
	rm -f $@
	$(AR) rcs $@ $(COMMON_OBJS)

define FAMRULE
generated/$(1)/driverlist.h: $(call fam_drv,$(1))
	mkdir -p generated/$(1)
	perl $(S)/dep/scripts/gamelist.pl -o $$@ -l generated/$(1)/gamelist.txt $$^ > /dev/null

obj/fam/$(1)/burn.o: $(S)/burn/burn.cpp generated/$(1)/driverlist.h
	@mkdir -p $$(dir $$@)
	@$$(CXX) -Igenerated/$(1) $$(CXXFLAGS) -MMD -MP -c $$< -o $$@ || echo "FALLO $$<"

libfba_$(1).a: $(call fam_objs,$(1))
	rm -f $$@
	$$(AR) rcs $$@ $$^
endef
$(foreach f,$(FAMILIES),$(eval $(call FAMRULE,$(f))))

obj/%.o: %.cpp
	@mkdir -p $(dir $@)
	@$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@ || echo "FALLO $<"

obj/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -MMD -MP -c $< -o $@ || echo "FALLO $<"

clean:
	rm -rf obj libfbacommon.a libfba_*.a

# Sonido: constantes decimales en precision simple (la PS2 solo tiene FPU de 32 bits)
# (los chips FM no: solo calculan tablas al arrancar y con doble precision salen exactas)
$(filter-out obj/$(S)/burn/snd/fm.o obj/$(S)/burn/snd/ym2151.o,$(filter obj/$(S)/burn/snd/%,$(OBJS))): OPT += -fsingle-precision-constant

# recompilar lo que use una cabecera cuando la cabecera cambie
-include $(shell find obj obja -name "*.d" 2>/dev/null)
