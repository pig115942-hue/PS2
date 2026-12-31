# HARVEST & HAVOC - PlayStation 2 (PS2SDK) Makefile
# Target: HARVEST.ELF (bootable via SYSTEM.CNF on ISO / CHD)

EE_BIN = HARVEST.ELF
EE_OBJS = \
	src/main.o \
	src/data_tables.o \
	src/economy.o \
	src/farm.o \
	src/npc.o \
	src/gfx.o \
	src/input.o \
	src/save.o

EE_CFLAGS += -O2 -Wall -Wno-unused-parameter -I$(PS2SDK)/ee/include -I$(PS2SDK)/common/include -I$(GSKIT)/include -Isrc
EE_LDFLAGS += -L$(PS2SDK)/ee/lib -L$(GSKIT)/lib
EE_LIBS += -lgskit -ldmakit -lpad -lmc -lpatches -lc -lkernel -lm

all: $(EE_BIN)

clean:
	rm -f $(EE_BIN) $(EE_OBJS)

iso: $(EE_BIN)
	mkdir -p iso_root
	cp $(EE_BIN) SYSTEM.CNF iso_root/
	mkisofs -l -o HARVEST_HAVOC.iso -V HARVEST_HAVOC -sysid PLAYSTATION iso_root/

chd: iso
	chdman createcd -i HARVEST_HAVOC.iso -o HARVEST_HAVOC.chd

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
