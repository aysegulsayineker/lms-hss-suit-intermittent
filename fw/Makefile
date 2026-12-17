# K1 Deney 1 firmware build.
#   make WOLFSSL=/path/to/wolfssl            -> build/*.elf for nRF52840 (Renode / board)
#   make WOLFSSL=/path/to/wolfssl PLAT=QEMU  -> build-qemu/*.elf (qemu mps2-an386, semihosting)
# Every variant uses the same compiler, flags, harness and wolfCrypt version.

WOLFSSL ?= ../../tools/wolfssl
PLAT    ?= NRF52840
CC      := arm-none-eabi-gcc
SIZE    := arm-none-eabi-size
OPT     ?= -O2
BUILD   := $(if $(filter QEMU,$(PLAT)),build-qemu,build)

CFLAGS  := -mcpu=cortex-m4 -mthumb -mfloat-abi=soft $(OPT) -g -ffunction-sections -fdata-sections \
           -DWOLFSSL_USER_SETTINGS -DPLAT_$(PLAT) -I. -I$(WOLFSSL) -Wall -Wno-unused-function
LDFLAGS = -T nrf52840.ld -nostartfiles -Wl,--gc-sections -specs=nano.specs -specs=nosys.specs \
           -Wl,-Map=$@.map

S := $(WOLFSSL)/wolfcrypt/src
COMMON_SRC := startup.c platform.c memtrack.c bench.c $(S)/memory.c $(S)/wc_port.c $(S)/error.c $(S)/logging.c
ED_SRC    := $(S)/ed25519.c $(S)/ge_operations.c $(S)/fe_operations.c $(S)/ge_low_mem.c $(S)/fe_low_mem.c $(S)/sha512.c $(S)/hash.c
MLDSA_SRC := $(S)/wc_mldsa.c $(S)/sha3.c $(S)/hash.c $(S)/sha256.c
LMS_SRC   := $(S)/wc_lms.c $(S)/wc_lms_impl.c $(S)/sha256.c $(S)/hash.c

VARIANTS := base ed25519 ed25519_small mldsa44_default mldsa44_smallmem mldsa44_nomalloc mldsa44_smallest lms_default lms_small

all: $(addprefix $(BUILD)/,$(addsuffix .elf,$(VARIANTS)))
	@$(SIZE) $^ | tee $(BUILD)/sizes.txt

$(BUILD):
	mkdir -p $@

$(BUILD)/base.elf: | $(BUILD)
	$(CC) $(CFLAGS) -DVARIANT_NAME='"base"' $(COMMON_SRC) $(LDFLAGS) -o $@
$(BUILD)/ed25519.elf: | $(BUILD)
	$(CC) $(CFLAGS) -DVAR_ED25519 -DVARIANT_NAME='"ed25519"' $(COMMON_SRC) $(ED_SRC) $(LDFLAGS) -o $@
$(BUILD)/ed25519_small.elf: | $(BUILD)
	$(CC) $(CFLAGS) -DVAR_ED25519 -DED_SMALL -DVARIANT_NAME='"ed25519_small"' $(COMMON_SRC) $(ED_SRC) $(LDFLAGS) -o $@
$(BUILD)/mldsa44_default.elf: | $(BUILD)
	$(CC) $(CFLAGS) -DVAR_MLDSA -DMLDSA_MEM=0 -DVARIANT_NAME='"mldsa44_default"' $(COMMON_SRC) $(MLDSA_SRC) $(LDFLAGS) -o $@
$(BUILD)/mldsa44_smallmem.elf: | $(BUILD)
	$(CC) $(CFLAGS) -DVAR_MLDSA -DMLDSA_MEM=1 -DVARIANT_NAME='"mldsa44_smallmem"' $(COMMON_SRC) $(MLDSA_SRC) $(LDFLAGS) -o $@
$(BUILD)/mldsa44_nomalloc.elf: | $(BUILD)
	$(CC) $(CFLAGS) -DVAR_MLDSA -DMLDSA_MEM=2 -DVARIANT_NAME='"mldsa44_nomalloc"' $(COMMON_SRC) $(MLDSA_SRC) $(LDFLAGS) -o $@
$(BUILD)/mldsa44_smallest.elf: | $(BUILD)
	$(CC) $(CFLAGS) -DVAR_MLDSA -DMLDSA_MEM=3 -DVARIANT_NAME='"mldsa44_smallest"' $(COMMON_SRC) $(MLDSA_SRC) $(LDFLAGS) -o $@
$(BUILD)/lms_default.elf: | $(BUILD)
	$(CC) $(CFLAGS) -DVAR_LMS -DVARIANT_NAME='"lms_default"' $(COMMON_SRC) $(LMS_SRC) $(LDFLAGS) -o $@
$(BUILD)/lms_small.elf: | $(BUILD)
	$(CC) $(CFLAGS) -DVAR_LMS -DLMS_SMALL -DVARIANT_NAME='"lms_small"' $(COMMON_SRC) $(LMS_SRC) $(LDFLAGS) -o $@

clean:
	rm -rf build build-qemu

.PHONY: all clean
