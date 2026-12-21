# FBA-PS2: un ELF por familia de sistemas. FBA.ELF (clasicos) es el que se arranca;
# los demas se cargan solos al elegir un juego de su familia.
FAMILIES = clasicos konami cps1 sega taito dataeast irem toaplan cave psikyo varios atari
CORE = ../core
S = $(CORE)/src
GSKIT ?= $(PS2DEV)/gsKit
CC  = mips64r5900el-ps2-elf-gcc
CXX = mips64r5900el-ps2-elf-g++
STRIP = mips64r5900el-ps2-elf-strip

IRX_FILES = iomanX fileXio sio2man padman usbd bdm bdmfs_fatfs usbmass_bd libsd audsrv
COMMON_OBJS = main.o ps2_frontend_glue.o gsrender.o $(IRX_FILES:%=%_irx.o)

INCS = -I. -I$(PS2SDK)/ee/include -I$(PS2SDK)/common/include -I$(GSKIT)/include -I$(PS2SDK)/ports/include \
	-I$(CORE)/ps2 -I$(CORE)/ps2/extra -I$(CORE)/generated -I$(S)/burn -I$(S)/burn/snd -I$(S)/burn/devices -I$(S)/cpu -I$(S)/cpu/z80 -I$(S)/cpu/m68k
CXXFLAGS = -D_EE -O2 -G0 -w -std=gnu++98 -fno-exceptions -fno-rtti -fpermissive -DBUILD_PS2 -DLSB_FIRST -D__cdecl= -D__fastcall= -DINLINE="static inline" $(INCS)
CFLAGS = -D_EE -O2 -G0 -w $(INCS)
LDFLAGS = -T$(PS2SDK)/ee/startup/linkfile -L$(PS2SDK)/ee/lib -L$(GSKIT)/lib -L$(PS2SDK)/ports/lib -L$(CORE) -Wl,-zmax-page-size=128
LIBS = -lfbacommon -lgskit_toolkit -lgskit -ldmakit -lunzip -lz -laudsrv -lpad -lfileXio -lpatches -lelf-loader -lcdvd -lm -lstdc++

ELFNAME_clasicos = FBA.ELF
elfname = $(if $(ELFNAME_$(1)),$(ELFNAME_$(1)),FBA_$(shell echo $(1) | tr a-z A-Z).ELF)
ALL_ELFS = $(foreach f,$(FAMILIES),out/$(call elfname,$(f)))

all: $(ALL_ELFS)

$(CORE)/generated/allgames.h: $(CORE)/ps2/mkallgames.py $(CORE)/blacklist.txt
	cd $(CORE) && D=src/burn/drv && python3 ps2/mkallgames.py generated/allgames.h blacklist.txt \
	  clasicos:$$D/pre90s,$$D/galaxian konami:$$D/konami cps1:$$D/capcom sega:$$D/sega taito:$$D/taito \
	  dataeast:$$D/dataeast irem:$$D/irem toaplan:$$D/toaplan cave:$$D/cave psikyo:$$D/psikyo \
	  varios:$$D/pst90s atari:$$D/atari

main.o: main.cpp $(CORE)/generated/allgames.h logo_data.h gsrender.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

%_irx.c:
	$(PS2SDK)/bin/bin2c $(PS2SDK)/iop/irx/$*.irx $@ $*_irx

%_irx.o: %_irx.c
	$(CC) $(CFLAGS) -c $< -o $@

define ELFRULE
fam_$(1).c:
	echo 'const int app_family = $(2);' > $$@
fam_$(1).o: fam_$(1).c
	$$(CC) $$(CFLAGS) -c $$< -o $$@
full/$(call elfname,$(1)): $$(COMMON_OBJS) fam_$(1).o $(CORE)/libfba_$(1).a $(CORE)/libfbacommon.a
	@mkdir -p full
	$$(CXX) $$(LDFLAGS) -o $$@ $$(COMMON_OBJS) fam_$(1).o -Wl,--start-group -lfba_$(1) $$(LIBS) -Wl,--end-group
out/$(call elfname,$(1)): full/$(call elfname,$(1))
	@mkdir -p out
	$$(STRIP) -o $$@ $$<
endef
$(foreach f,$(FAMILIES),$(eval $(call ELFRULE,$(f),$(words $(wordlist 1,$(shell n=0; for x in $(FAMILIES); do [ $$x = $(f) ] && echo $$n && break; n=$$((n+1)); done),x $(FAMILIES))))))

clean:
	rm -rf full out *.o *_irx.c fam_*.c
