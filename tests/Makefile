# Host tests for the kernel-independent parts of the modules.
# Works with GNU make and BSD make; needs a C compiler and gcov.
#
#   test_board       driver/common/rpisoc_board.c (board profiles)
#   test_temp        driver/rpitemp/rpitemp_conv.c, rpitemp_hw.c
#   test_freq_prop   driver/rpifreq/rpifreq_prop.c (firmware messages)
#   test_freq_levels driver/rpifreq/rpifreq_levels.c (level table)
#   test_freq_mbox   driver/rpifreq/rpifreq_mbox_hw.c (mailbox registers)
#   test_wdog        driver/rpiwdog/rpiwdog_hw.c
#   test_rng         driver/rpirng/rpirng_hw.c
#   test_power_dom   driver/rpipower/rpipower_dom.c (domain table, rules)
#   test_power_prop  driver/rpipower/rpipower_prop.c (firmware value words)
#   test_gio         driver/rpigio/rpigio_rule.c (GIO bank rules)
#   test_clk         driver/rpiclk/rpiclk_calc.c, rpiclk_hw.c (GPCLK maths, sequences)
#   test_bscs        driver/rpibscs/rpibscs_{ring,hw,pin,ranges}.c (BSC slave)
#   test_auxspi      driver/rpiauxspi/rpiauxspi_hw.c (aux SPI logic)
#   test_pmic        driver/rpipmic/rpipmic_conv.c (PMIC registers, conversion)
#   test_vcprop      tools/vcprop_msg.c (/dev/vcio probe without the device)
#   test_vcgencmd    tools/vcprop_gencmd.c, tools/vcprop_throttled.c,
#                    driver/common/rpisoc_gencmd.c (command value buffer)
#   test_fwtext      driver/common/rpisoc_fwtext.c (measure_temp, pmic_read_adc)
#   test_wdograte    tools/wdograte_fit.c (WDOG countdown fit)
#   test_gpiocount   tools/gpiocount_calc.c (edge frequency, duty, pin rules)
#   test_efitime     tools/efitime_calc.c (EFI time fields to epoch)
#   test_pciedump    tools/pciedump_regs.c, pciedump_decode.c (PCIe controller dump)
#   test_softwire    tools/softwire/softwire_{pull,mirror,i2c,args,text}.c (pull
#                    sequences, mirror loop, bit-banged I2C against a slave model)
#
# `make test-tools` runs the stub-driven tests of the on-target scripts in
# ../tools (POSIX sh and awk only; see the branch map in test_tools.sh).
#
# `make coverage` fails when a file is below 98% of lines or branches.

CC ?=		cc
D =		../driver
T =		../tools
W =		../tools/softwire
TESTFLAGS =	-std=c11 -Wall -Wextra -Werror -O0 -g --coverage -I$(D)/common
TESTS =		test_board test_temp test_freq_prop test_freq_levels \
		test_freq_mbox test_wdog test_rng test_power_dom test_power_prop \
		test_gio test_clk test_bscs test_auxspi test_pmic test_vcprop test_vcgencmd \
		test_fwtext \
		test_wdograte test_gpiocount test_efitime test_pciedump test_softwire

all: test

test_board: test_board.c check.h $(D)/common/rpisoc_board.c $(D)/common/rpisoc_board.h
	$(CC) $(TESTFLAGS) -o $@ test_board.c $(D)/common/rpisoc_board.c

test_temp: test_temp.c check.h $(D)/rpitemp/rpitemp_conv.c $(D)/rpitemp/rpitemp_conv.h $(D)/rpitemp/rpitemp_hw.c $(D)/rpitemp/rpitemp_hw.h
	$(CC) $(TESTFLAGS) -I$(D)/rpitemp -o $@ test_temp.c $(D)/rpitemp/rpitemp_conv.c $(D)/rpitemp/rpitemp_hw.c

test_freq_prop: test_freq_prop.c check.h $(D)/rpifreq/rpifreq_prop.c $(D)/rpifreq/rpifreq_prop.h
	$(CC) $(TESTFLAGS) -I$(D)/rpifreq -o $@ test_freq_prop.c $(D)/rpifreq/rpifreq_prop.c

test_freq_levels: test_freq_levels.c check.h $(D)/rpifreq/rpifreq_levels.c $(D)/rpifreq/rpifreq_levels.h
	$(CC) $(TESTFLAGS) -I$(D)/rpifreq -o $@ test_freq_levels.c $(D)/rpifreq/rpifreq_levels.c

test_freq_mbox: test_freq_mbox.c check.h $(D)/rpifreq/rpifreq_mbox_hw.c $(D)/rpifreq/rpifreq_mbox_hw.h
	$(CC) $(TESTFLAGS) -I$(D)/rpifreq -o $@ test_freq_mbox.c $(D)/rpifreq/rpifreq_mbox_hw.c

test_wdog: test_wdog.c check.h $(D)/rpiwdog/rpiwdog_hw.c $(D)/rpiwdog/rpiwdog_hw.h $(D)/rpiwdog/rpiwdog_reg.h
	$(CC) $(TESTFLAGS) -I$(D)/rpiwdog -o $@ test_wdog.c $(D)/rpiwdog/rpiwdog_hw.c

test_rng: test_rng.c check.h $(D)/rpirng/rpirng_hw.c $(D)/rpirng/rpirng_hw.h $(D)/rpirng/rpirng_reg.h
	$(CC) $(TESTFLAGS) -I$(D)/rpirng -o $@ test_rng.c $(D)/rpirng/rpirng_hw.c

test_power_dom: test_power_dom.c check.h $(D)/rpipower/rpipower_dom.c $(D)/rpipower/rpipower_dom.h
	$(CC) $(TESTFLAGS) -I$(D)/rpipower -o $@ test_power_dom.c $(D)/rpipower/rpipower_dom.c

test_power_prop: test_power_prop.c check.h $(D)/rpipower/rpipower_prop.c $(D)/rpipower/rpipower_prop.h
	$(CC) $(TESTFLAGS) -I$(D)/rpipower -o $@ test_power_prop.c $(D)/rpipower/rpipower_prop.c

test_gio: test_gio.c check.h $(D)/rpigio/rpigio_rule.c $(D)/rpigio/rpigio_rule.h
	$(CC) $(TESTFLAGS) -I$(D)/rpigio -o $@ test_gio.c $(D)/rpigio/rpigio_rule.c

test_clk: test_clk.c check.h $(D)/rpiclk/rpiclk_calc.c $(D)/rpiclk/rpiclk_calc.h $(D)/rpiclk/rpiclk_hw.c $(D)/rpiclk/rpiclk_hw.h
	$(CC) $(TESTFLAGS) -I$(D)/rpiclk -o $@ test_clk.c $(D)/rpiclk/rpiclk_calc.c $(D)/rpiclk/rpiclk_hw.c
test_bscs: test_bscs.c check.h $(D)/rpibscs/rpibscs_ring.c $(D)/rpibscs/rpibscs_ring.h $(D)/rpibscs/rpibscs_hw.c $(D)/rpibscs/rpibscs_hw.h $(D)/rpibscs/rpibscs_pin.c $(D)/rpibscs/rpibscs_pin.h $(D)/rpibscs/rpibscs_ranges.c $(D)/rpibscs/rpibscs_ranges.h $(D)/rpibscs/rpibscs_reg.h
	$(CC) $(TESTFLAGS) -I$(D)/rpibscs -o $@ test_bscs.c $(D)/rpibscs/rpibscs_ring.c $(D)/rpibscs/rpibscs_hw.c $(D)/rpibscs/rpibscs_pin.c $(D)/rpibscs/rpibscs_ranges.c
test_auxspi: test_auxspi.c check.h $(D)/rpiauxspi/rpiauxspi_hw.c $(D)/rpiauxspi/rpiauxspi_hw.h $(D)/rpiauxspi/rpiauxspi_reg.h
	$(CC) $(TESTFLAGS) -I$(D)/rpiauxspi -o $@ test_auxspi.c $(D)/rpiauxspi/rpiauxspi_hw.c

test_pmic: test_pmic.c check.h $(D)/rpipmic/rpipmic_conv.c $(D)/rpipmic/rpipmic_conv.h
	$(CC) $(TESTFLAGS) -I$(D)/rpipmic -o $@ test_pmic.c $(D)/rpipmic/rpipmic_conv.c

test_vcprop: test_vcprop.c check.h $(T)/vcprop_msg.c $(T)/vcprop_msg.h $(T)/vcprop_gencmd.c $(T)/vcprop_gencmd.h $(T)/vcprop_throttled.c $(T)/vcprop_throttled.h $(D)/rpifreq/rpifreq_prop.c $(D)/rpifreq/rpifreq_prop.h $(D)/common/rpisoc_gencmd.c $(D)/common/rpisoc_gencmd.h $(D)/rpipower/rpipower_prop.h
	$(CC) $(TESTFLAGS) -I$(T) -I$(D)/rpifreq -I$(D)/rpipower -o $@ test_vcprop.c $(T)/vcprop_msg.c $(T)/vcprop_gencmd.c $(T)/vcprop_throttled.c $(D)/rpifreq/rpifreq_prop.c $(D)/common/rpisoc_gencmd.c

test_vcgencmd: test_vcgencmd.c check.h $(T)/vcprop_msg.h $(T)/vcprop_gencmd.c $(T)/vcprop_gencmd.h $(T)/vcprop_throttled.c $(T)/vcprop_throttled.h $(D)/rpifreq/rpifreq_prop.h $(D)/common/rpisoc_gencmd.c $(D)/common/rpisoc_gencmd.h
	$(CC) $(TESTFLAGS) -I$(T) -I$(D)/rpifreq -I$(D)/rpipower -o $@ test_vcgencmd.c $(T)/vcprop_gencmd.c $(T)/vcprop_throttled.c $(D)/common/rpisoc_gencmd.c

test_fwtext: test_fwtext.c check.h $(D)/common/rpisoc_fwtext.c $(D)/common/rpisoc_fwtext.h $(D)/common/rpisoc_gencmd.c $(D)/common/rpisoc_gencmd.h
	$(CC) $(TESTFLAGS) -o $@ test_fwtext.c $(D)/common/rpisoc_fwtext.c $(D)/common/rpisoc_gencmd.c

test_wdograte: test_wdograte.c check.h $(T)/wdograte_fit.c $(T)/wdograte_fit.h
	$(CC) $(TESTFLAGS) -I$(T) -o $@ test_wdograte.c $(T)/wdograte_fit.c -lm

test_gpiocount: test_gpiocount.c check.h $(T)/gpiocount_calc.c $(T)/gpiocount_calc.h
	$(CC) $(TESTFLAGS) -I$(T) -o $@ test_gpiocount.c $(T)/gpiocount_calc.c -lm

test_efitime: test_efitime.c check.h $(T)/efitime_calc.c $(T)/efitime_calc.h
	$(CC) $(TESTFLAGS) -I$(T) -o $@ test_efitime.c $(T)/efitime_calc.c

test_pciedump: test_pciedump.c check.h $(T)/pciedump_regs.c $(T)/pciedump_regs.h $(T)/pciedump_decode.c $(T)/pciedump_decode.h
	$(CC) $(TESTFLAGS) -I$(T) -o $@ test_pciedump.c $(T)/pciedump_regs.c $(T)/pciedump_decode.c

SOFTWIRE_SRCS =	$(W)/softwire_pull.c $(W)/softwire_mirror.c $(W)/softwire_i2c.c \
		$(W)/softwire_args.c $(W)/softwire_text.c $(D)/rpibscs/rpibscs_pin.c
SOFTWIRE_HDRS =	$(W)/softwire_pull.h $(W)/softwire_mirror.h $(W)/softwire_i2c.h \
		$(W)/softwire_args.h $(W)/softwire_text.h

test_softwire: test_softwire.c check.h $(SOFTWIRE_SRCS) $(SOFTWIRE_HDRS)
	$(CC) $(TESTFLAGS) -I$(W) -I$(D)/rpibscs -o $@ test_softwire.c $(SOFTWIRE_SRCS)

test: $(TESTS)
	./test_board
	./test_temp
	./test_freq_prop
	./test_freq_levels
	./test_freq_mbox
	./test_wdog
	./test_rng
	./test_power_dom
	./test_power_prop
	./test_gio
	./test_clk
	./test_bscs
	./test_auxspi
	./test_pmic
	./test_vcprop
	./test_vcgencmd
	./test_fwtext
	./test_wdograte
	./test_gpiocount
	./test_efitime
	./test_pciedump
	./test_softwire

coverage: test
	sh coverage.sh test_board rpisoc_board
	sh coverage.sh test_temp rpitemp_conv
	sh coverage.sh test_temp rpitemp_hw
	sh coverage.sh test_freq_prop rpifreq_prop
	sh coverage.sh test_freq_levels rpifreq_levels
	sh coverage.sh test_freq_mbox rpifreq_mbox_hw
	sh coverage.sh test_wdog rpiwdog_hw
	sh coverage.sh test_rng rpirng_hw
	sh coverage.sh test_power_dom rpipower_dom
	sh coverage.sh test_power_prop rpipower_prop
	sh coverage.sh test_gio rpigio_rule
	sh coverage.sh test_clk rpiclk_calc
	sh coverage.sh test_clk rpiclk_hw
	sh coverage.sh test_bscs rpibscs_ring
	sh coverage.sh test_bscs rpibscs_hw
	sh coverage.sh test_bscs rpibscs_pin
	sh coverage.sh test_bscs rpibscs_ranges
	sh coverage.sh test_auxspi rpiauxspi_hw
	sh coverage.sh test_pmic rpipmic_conv
	sh coverage.sh test_vcprop vcprop_msg
	sh coverage.sh test_vcgencmd vcprop_gencmd
	sh coverage.sh test_vcgencmd vcprop_throttled
	sh coverage.sh test_vcgencmd rpisoc_gencmd
	sh coverage.sh test_fwtext rpisoc_fwtext
	sh coverage.sh test_wdograte wdograte_fit
	sh coverage.sh test_gpiocount gpiocount_calc
	sh coverage.sh test_efitime efitime_calc
	sh coverage.sh test_pciedump pciedump_regs
	sh coverage.sh test_pciedump pciedump_decode
	sh coverage.sh test_softwire softwire_pull
	sh coverage.sh test_softwire softwire_mirror
	sh coverage.sh test_softwire softwire_i2c
	sh coverage.sh test_softwire softwire_args
	sh coverage.sh test_softwire softwire_text

test-tools:
	sh ./test_tools.sh

clean:
	rm -f $(TESTS) *.gcda *.gcno *.gcov

.PHONY: all test test-tools coverage clean
