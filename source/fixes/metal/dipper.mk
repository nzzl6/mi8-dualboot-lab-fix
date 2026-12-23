DIPPER_PLUGIN_DIR ?= out/ios
DIPPER_PLUGIN_SOURCE ?= MetalDipper.m

.PHONY: dipper-plugin
dipper-plugin: out/ios/libhakios-metal.a
	$(HAKIOS)/xnu-deps/host/bin/xnu-clang -arch arm64 -isysroot $(SDK) -miphoneos-version-min=16.0 -O2 -Iinclude -fblocks -c "$(DIPPER_PLUGIN_SOURCE)" -o "$(DIPPER_PLUGIN_DIR)/MetalCA.o"
	$(IOS_CXX) -bundle -o "$(DIPPER_PLUGIN_DIR)/HakiosMetal" "$(DIPPER_PLUGIN_DIR)/MetalCA.o" $< $(IOS_LIBS) -framework Foundation -framework Metal -framework IOKit -framework CoreFoundation -framework IOSurface -lobjc
	$(THEOS)/toolchain/linux/iphone/bin/ldid -S "$(DIPPER_PLUGIN_DIR)/HakiosMetal"
