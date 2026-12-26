OBJS += \
$(OUT_PATH)/app.o \
$(OUT_PATH)/app_att.o \
$(OUT_PATH)/ble.o \
$(OUT_PATH)/cmd_parser.o \
$(OUT_PATH)/flash.o \
$(OUT_PATH)/time.o \
$(OUT_PATH)/epd_spi.o \
$(OUT_PATH)/epd_uc8176.o \
$(OUT_PATH)/epd.o \
$(OUT_PATH)/mygfx.o \
$(OUT_PATH)/ota.o \
$(OUT_PATH)/inktag_protocol_core.o \
$(OUT_PATH)/inktag_packbits.o \
$(OUT_PATH)/inktag_ble_identity.o \
$(OUT_PATH)/inktag_telink_ble.o \
$(OUT_PATH)/inktag_display_completion.o \
$(OUT_PATH)/inktag_ota_progress.o \
$(OUT_PATH)/inktag_ota_ui.o \
$(OUT_PATH)/wzbz_compat.o \
$(OUT_PATH)/wzbz_legacy_ota.o \
$(OUT_PATH)/bowtz_rgb_led.o \
$(OUT_PATH)/epd_calendar.o \
$(OUT_PATH)/reference_ui.o \
$(OUT_PATH)/reference_calendar.o \
$(OUT_PATH)/battery.o \
$(OUT_PATH)/wzbz_storage.o \
$(OUT_PATH)/wzbz_scene_ui.o \
$(OUT_PATH)/bowtz_board.o \
$(OUT_PATH)/bowtz_gallery_store.o \
$(OUT_PATH)/inktag_gallery.o \
$(OUT_PATH)/main.o

# Each subdirectory must supply rules for building sources it contributes
$(OUT_PATH)/%.o: ./src/%.c
	@echo 'Building file: $<'
	@$(TC32_COMPILER_PATH)tc32-elf-gcc $(GCC_FLAGS) $(INCLUDE_PATHS) -c -o"$@" "$<"
