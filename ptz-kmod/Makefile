obj-m += afterveda_ptz.o
afterveda_ptz-y := afterveda_ptz_driver.o afterveda_ptz_pwm.o afterveda_ptz_cmd.o afterveda_ptz_chardev.o

KDIR ?= /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)
DTC ?= dtc

.PHONY: all modules overlay clean

all: modules overlay

modules:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

overlay: afterveda-ptz.dtbo

afterveda-ptz.dtbo: overlays/afterveda-ptz-overlay.dts
	$(DTC) -@ -I dts -O dtb -o $@ $<

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
	$(RM) afterveda-ptz.dtbo
