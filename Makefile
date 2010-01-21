.PHONY : all
all:
	cd arch_qsd8k && $(MAKE)
	cd arch_armv6 && $(MAKE)
	cd libboot && $(MAKE)
	cd libc && $(MAKE)
	cd usbloader && $(MAKE)
