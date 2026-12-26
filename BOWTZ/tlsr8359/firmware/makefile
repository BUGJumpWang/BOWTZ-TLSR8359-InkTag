TEL_CHIP := -DCHIP_TYPE=CHIP_TYPE_8258

ifeq ($(OS), Windows_NT)
    TC32_COMPILER_PATH := "tc32_windows\\bin\\"
    WINDOWS_PREFIX := $(TC32_COMPILER_PATH)
    LINUX_CHMOD :=
else
    TC32_COMPILER_PATH := ./tc32_linux/bin/
    WINDOWS_PREFIX :=
    LINUX_CHMOD := chmod 777 -R ./tc32_linux/
endif

LIBS := -llt_8258
TEL_PATH := ./
PROJECT_NAME := BOWTZ_ESL
PROJECT_PATH := ./src
PROJECT_PATH_STATIC := ./static_src
OUT_PATH := ./out

ifeq (,$(wildcard $(TEL_PATH)/make/makefile))
$(error "Missing make/makefile. Run BUILD_WINDOWS.bat or GET_BUILD_TOOLS.bat first.")
endif

OBJ_SRCS :=
S_SRCS :=
ASM_SRCS :=
C_SRCS :=
S_UPPER_SRCS :=
O_SRCS :=
FLASH_IMAGE :=
ELFS :=
OBJS :=
LST :=
SIZEDUMMY :=
OUT_DIR :=

GCC_FLAGS := \
-ffunction-sections \
-fdata-sections \
-Wall \
-O2 \
-fpack-struct \
-fshort-enums \
-finline-small-functions \
-std=gnu99 \
-funsigned-char \
-fshort-wchar \
-fms-extensions \
-Wno-unused

ifeq ($(OS), Windows_NT)
    TC32_SYSROOT_DIR := $(abspath $(TEL_PATH)/tc32_windows/tc32-elf/include)
    TC32_SYSROOT_INCLUDE := -I"$(TC32_SYSROOT_DIR)" -isystem "$(TC32_SYSROOT_DIR)"
else
    TC32_SYSROOT_DIR := $(abspath $(TEL_PATH)/tc32_linux/tc32-elf/include)
    TC32_SYSROOT_INCLUDE := -I"$(TC32_SYSROOT_DIR)" -isystem "$(TC32_SYSROOT_DIR)"
endif
INCLUDE_PATHS := -I$(TEL_PATH)/components -I$(PROJECT_PATH) $(TC32_SYSROOT_INCLUDE)
GCC_FLAGS += $(TEL_CHIP)
BOWTZ_CLOCK_PARTIAL_REFRESH ?= 0
GCC_FLAGS += -DBOWTZ_CLOCK_PARTIAL_REFRESH=$(BOWTZ_CLOCK_PARTIAL_REFRESH)
BOWTZ_GALLERY_STORE_ENABLE ?= 0
BOWTZ_GALLERY_EXPECTED_JEDEC ?= 0
GCC_FLAGS += -DBOWTZ_GALLERY_STORE_ENABLE=$(BOWTZ_GALLERY_STORE_ENABLE) -DBOWTZ_GALLERY_EXPECTED_JEDEC=$(BOWTZ_GALLERY_EXPECTED_JEDEC)
BOWTZ_DIAG_OFFLINE_AWAKE ?= 0
GCC_FLAGS += -DBOWTZ_DIAG_OFFLINE_AWAKE=$(BOWTZ_DIAG_OFFLINE_AWAKE)
LS_FLAGS := $(PROJECT_PATH_STATIC)/boot.link

-include $(TEL_PATH)/make/application.mk
-include $(TEL_PATH)/make/common.mk
-include $(TEL_PATH)/make/vendor_common.mk
-include $(TEL_PATH)/make/tinyFlash.mk
-include $(TEL_PATH)/make/drivers_8258.mk
-include $(PROJECT_PATH_STATIC)/div_mod.mk

ifeq ($(USE_FREE_RTOS), 1)
-include $(TEL_PATH)/make/freertos.mk
GCC_FLAGS += -DUSE_FREE_RTOS
endif

-include $(PROJECT_PATH)/project.mk
BOWTZ_ENABLE_WZBZ_WEBUI ?= 0
GCC_FLAGS += -DBOWTZ_ENABLE_WZBZ_WEBUI=$(BOWTZ_ENABLE_WZBZ_WEBUI)
ifneq ($(BOWTZ_ENABLE_WZBZ_WEBUI),1)
OBJS := $(filter-out $(OUT_PATH)/wzbz_%.o,$(OBJS))
endif
-include $(PROJECT_PATH_STATIC)/boot.mk

LST_FILE := $(OUT_PATH)/$(PROJECT_NAME).lst
BIN_FILE := $(OUT_PATH)/../$(PROJECT_NAME).bin
ELF_FILE := $(OUT_PATH)/$(PROJECT_NAME).elf

all: chmod_all pre-build main-build
main-build: $(ELF_FILE) secondary-outputs

$(ELF_FILE): $(OBJS) $(USER_OBJS)
	@echo 'Building Standard target: $@'
	@$(TC32_COMPILER_PATH)tc32-elf-ld --gc-sections -L $(TEL_PATH)/components/proj_lib -T $(LS_FLAGS) -o $(ELF_FILE) $(OBJS) $(USER_OBJS) $(LIBS)
	@echo 'Finished building target: $@'

$(LST_FILE): $(ELF_FILE)
	@$(TC32_COMPILER_PATH)tc32-elf-objdump -x -D -l -S $(ELF_FILE) > $(LST_FILE)

$(BIN_FILE): $(ELF_FILE)
	@$(TC32_COMPILER_PATH)tc32-elf-objcopy -v -O binary $(ELF_FILE) $(BIN_FILE)
	@python $(TEL_PATH)/make/tl_firmware_tools.py add_crc $(BIN_FILE)

sizedummy: $(ELF_FILE)
	@$(TC32_COMPILER_PATH)tc32-elf-size -t $(ELF_FILE)

clean:
	-$(WINDOWS_PREFIX)rm $(FLASH_IMAGE) $(ELFS) $(OBJS) $(LST) $(ELF_FILE) $(BIN_FILE) $(LST_FILE)

pre-build:
	$(WINDOWS_PREFIX)mkdir -p $(foreach s,$(OUT_DIR),$(OUT_PATH)$(s))

chmod_all:
	-@$(LINUX_CHMOD)

secondary-outputs: $(BIN_FILE) $(LST_FILE) sizedummy

.PHONY: all clean pre-build chmod_all
.SECONDARY: main-build
