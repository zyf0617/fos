DETECTED_TOOLPREFIX := $(shell for prefix in riscv64-unknown-elf- riscv64-elf- riscv64-none-elf- riscv64-linux-gnu-; do \
	if command -v $${prefix}gcc >/dev/null 2>&1; then echo $$prefix; break; fi; \
	done)
TOOLPREFIX ?= $(or $(DETECTED_TOOLPREFIX),riscv64-unknown-elf-)

CC = $(TOOLPREFIX)gcc
LD = $(TOOLPREFIX)ld
QEMU = qemu-system-riscv64

CFLAGS = -Wall -Werror -O0 -ggdb
CFLAGS += -march=rv64gc -mabi=lp64
CFLAGS += -mcmodel=medany -ffreestanding -fno-common -fno-builtin -nostdlib
CFLAGS += -mno-relax

LDFLAGS = -z max-page-size=4096

OBJS = entry.o start.o main.o uart.o printf.o

kernel.elf: $(OBJS) kernel.ld
	$(LD) $(LDFLAGS) -T kernel.ld -o kernel.elf $(OBJS)

entry.o: entry.S
	$(CC) $(CFLAGS) -c -o entry.o entry.S

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

run: kernel.elf
	$(QEMU) -machine virt -bios none -kernel kernel.elf -smp 2 -nographic

clean:
	rm -f *.o kernel.elf
