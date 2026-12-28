PLATFORM ?= qemu
ifneq ($(PLATFORM),qemu)
ifneq ($(PLATFORM),vf2)
$(error unsupported PLATFORM: $(PLATFORM))
endif
endif
CPUNUM ?= 2
ifneq ($(CPUNUM),1)
ifneq ($(CPUNUM),2)
$(error CPUNUM must be 1 or 2)
endif
endif
# 引入通用配置文件
include common.mk
.DEFAULT_GOAL := build

# Lab6/Lab7/Lab8/Lab9默认；前序实验继续使用原 ABI。
LAB6 ?= $(if $(filter 1,$(TESTING) $(LAB5_TEST)),0,1)
LAB6_TEST ?= 0
LAB7 ?= $(if $(or $(filter 0,$(LAB6)),$(filter 1,$(TESTING) $(LAB5_TEST) $(LAB6_TEST))),0,1)
LAB7_TEST ?= 0
LAB7_BUF_TEST ?= $(LAB7_TEST)
LAB8 ?= $(if $(or $(filter 0,$(LAB6) $(LAB7)),$(filter 1,$(TESTING) $(LAB5_TEST) $(LAB6_TEST) $(LAB7_TEST))),0,1)
LAB8_TEST ?= 0
LAB9 ?= $(if $(or $(filter 0,$(LAB6) $(LAB7) $(LAB8)),$(filter 1,$(TESTING) $(LAB5_TEST) $(LAB6_TEST) $(LAB7_TEST) $(LAB8_TEST))),0,1)
LAB9_TEST_NAME ?= test_1
ifneq ($(LAB6),0)
ifneq ($(LAB6),1)
$(error LAB6 must be 0 or 1)
endif
endif
ifneq ($(LAB7),0)
ifneq ($(LAB7),1)
$(error LAB7 must be 0 or 1)
endif
endif
ifneq ($(LAB8),0)
ifneq ($(LAB8),1)
$(error LAB8 must be 0 or 1)
endif
endif
ifneq ($(LAB9),0)
ifneq ($(LAB9),1)
$(error LAB9 must be 0 or 1)
endif
endif
ifeq ($(LAB7),1)
ifneq ($(LAB6),1)
$(error LAB7 requires LAB6=1)
endif
endif
ifeq ($(LAB8),1)
ifneq ($(LAB7),1)
$(error LAB8 requires LAB7=1)
endif
endif
ifeq ($(LAB9),1)
ifneq ($(LAB8),1)
$(error LAB9 requires LAB8=1)
endif
endif
ifeq ($(LAB6),1)
ifneq ($(filter 1,$(TESTING) $(LAB5_TEST)),)
$(error LAB6 cannot be combined with Lab 3–5 test modes)
endif
else
ifneq ($(CPUNUM),2)
$(error Lab 5 QEMU requires CPUNUM=2)
endif
endif
CFLAGS += -DLAB6=$(LAB6) -DLAB6_TEST=$(LAB6_TEST) -DLAB7=$(LAB7) -DLAB7_TEST=$(LAB7_TEST) -DLAB8=$(LAB8) -DLAB9=$(LAB9)
ifeq ($(LAB9),1)
CFLAGS += -DLAB9_TEST_NAME=\"$(LAB9_TEST_NAME)\"
endif
ifeq ($(LAB7_BUF_TEST),1)
CFLAGS += -DLAB7_BUF_TEST
endif
ifeq ($(LAB8_TEST),1)
CFLAGS += -DLAB8_TEST
endif
ifeq ($(PLATFORM),qemu)
CFLAGS += -DNCPU=$(CPUNUM)
endif
ifneq ($(LAB6_TEST),0)
ifneq ($(LAB6_TEST),1)
$(error LAB6_TEST must be 0 or 1)
endif
ifneq ($(LAB6),1)
$(error LAB6_TEST requires LAB6=1)
endif
CFLAGS += -DLAB6_TESTING
endif

BOOT_USER ?= 1
SCENARIO ?= 0
ifeq ($(PLATFORM),vf2)
CFLAGS += -DVISIONFIVE2
endif
LAB5_TEST ?= 0
ifeq ($(LAB5_TEST),1)
CFLAGS += -DLAB5_TEST
endif
CFLAGS += -DLAB4_BOOT_USER=$(BOOT_USER) -DLAB4_SCENARIO=$(SCENARIO)
CFLAGS += -I$(TARGET)/user
ifeq ($(TESTING),1)
CFLAGS += -DLAB4_TEST
endif

# 自动探测本机可用的RISC-V工具链前缀
# common.mk中默认是riscv64-linux-gnu-, 但有些环境(例如macOS上的brew)装的是riscv64-unknown-elf-
# 探测不到任何工具链时保留common.mk中的默认值, 命令行传入的TOOLPREFIX优先级最高:
#   make TOOLPREFIX=riscv64-linux-gnu-
DETECTED_TOOLPREFIX := $(shell \
	for p in riscv64-linux-gnu- riscv64-unknown-elf- riscv64-elf- riscv64-none-elf-; do \
		if command -v $${p}gcc >/dev/null 2>&1; then echo $$p; break; fi; \
	done)
ifneq ($(DETECTED_TOOLPREFIX),)
TOOLPREFIX = $(DETECTED_TOOLPREFIX)
endif

# QEMU核数已在文件开头校验；NCPU由平台头文件定义。
# 定义目标文件输出目录
TARGET ?= target/$(PLATFORM)
# 定义各模块路径
KernelPath = src/kernel
UserPath = src/user
MKFSPath = src/mkfs
# 内核链接脚本
KERNEL_LD = $(TARGET)/kernel/kernel.ld
# 用户程序链接脚本 (用户程序从USER_BASE = 0x1000开始执行)
USER_LD    = user.ld
USER_TEST_LD = user_test.ld
# 定义内核目标文件路径
ELFKernel = $(TARGET)/kernel/kernel-$(PLATFORM).elf
NakedKernel = $(TARGET)/kernel/kernel-$(PLATFORM).bin
# 定义用户程序的目标文件路径
ELFUser = $(TARGET)/user/initcode.elf
NakedUser = $(TARGET)/user/initcode.bin
# initcode数组的头文件 (由proc.c直接#include)
InitcodeHeader = $(TARGET)/user/initcode.h
DISKIMG = $(TARGET)/mkfs/disk.img

# 收集内核源代码文件（.c和.S汇编文件）
KernelSourceFile = $(wildcard $(KernelPath)/*.c) $(wildcard $(KernelPath)/*.S)
KernelSourceFile += $(wildcard $(KernelPath)/*/*.c) $(wildcard $(KernelPath)/*/*.S)
# 收集用户态源代码文件
ifeq ($(LAB9),1)
UserSourceFile = $(UserPath)/initcode.c
USER_LIB_C     = $(UserPath)/syscall.c $(UserPath)/help.c
USER_TEST_C    = $(filter-out $(UserPath)/initcode.c $(USER_LIB_C), $(wildcard $(UserPath)/*.c))
else
UserSourceFile = $(UserPath)/initcode.c
USER_LIB_C     =
USER_TEST_C    =
endif
ifeq ($(LAB5_TEST),1)
UserSourceFile = tests/lab5_user.c
endif
ifeq ($(TESTING),1)
UserSourceFile += tests/user_context.S
endif
ifeq ($(LAB6_TEST),1)
UserSourceFile = tests/lab6_user.c tests/rr_context.S
endif

# 生成目标文件（.o）路径列表
KernelOBJ = $(patsubst $(KernelPath)/%.S, $(TARGET)/kernel/%.o, $(filter %.S, $(KernelSourceFile)))
KernelOBJ += $(patsubst $(KernelPath)/%.c, $(TARGET)/kernel/%.o, $(filter %.c, $(KernelSourceFile)))
UserOBJ = $(patsubst $(UserPath)/%.c, $(TARGET)/user/%.o, $(filter %.c, $(UserSourceFile)))
USER_LIB_OBJ = $(patsubst $(UserPath)/%.c, $(TARGET)/user/%.o, $(USER_LIB_C))
USER_TEST_OBJ = $(patsubst $(UserPath)/%.c, $(TARGET)/user/%.o, $(USER_TEST_C))
USER_TEST_ELF = $(patsubst $(UserPath)/%.c, $(TARGET)/user/%.elf, $(USER_TEST_C))
ifeq ($(LAB5_TEST),1)
UserOBJ = $(TARGET)/user/lab5_user.o
endif
ifeq ($(TESTING),1)
UserOBJ += $(TARGET)/user/user_context.o
endif
ifeq ($(LAB6_TEST),1)
UserOBJ = $(TARGET)/user/lab6_user.o $(TARGET)/user/rr_context.o
endif

$(TARGET)/user/lab6_user.o: tests/lab6_user.c | $(TARGET)
	$(CC) $(CFLAGS) -c -o $@ $<

# QEMU模拟器配置
QEMU     = qemu-system-riscv64  # 指定QEMU程序
OPENSBI ?= default
QEMUOPTS = -machine virt -bios $(OPENSBI) -kernel $(ELFKernel)  # 使用OpenSBI启动S-mode内核
QEMUOPTS += -m 130M -smp $(CPUNUM) -nographic  # 物理内存从0x80000000到0x88200000
ifeq ($(LAB7),1)
QEMUOPTS += -drive file=$(DISKIMG),if=none,format=raw,id=x0
QEMUOPTS += -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0
endif

# 调试相关配置
GDBPORT = $(shell expr `id -u` % 5000 + 25000)  # 动态计算GDB端口号
# 根据QEMU版本选择合适的GDB调试参数
QEMUGDB = $(shell if $(QEMU) -help | grep -q '^-gdb'; \
	then echo "-gdb tcp::$(GDBPORT)"; \
	else echo "-s -p $(GDBPORT)"; fi)

# 引入编译器生成的依赖文件(.d)
# CFLAGS中的-MD会为每个.o生成同名的.d文件, 里面记录了该目标文件依赖的所有头文件
# 不引入它们的话, 修改头文件(例如timer/type.h中的INTERVAL)不会触发重新编译
-include $(KernelOBJ:.o=.d) $(UserOBJ:.o=.d) $(USER_LIB_OBJ:.o=.d) $(USER_TEST_OBJ:.o=.d)

# 生成GDB初始化文件
.gdbinit: .gdbinit.tmpl-riscv
	sed "s/:1234/:$(GDBPORT)/" < $^ > $@

# 运行目标：先构建再启动QEMU
ifeq ($(PLATFORM),qemu)
run: build
	$(QEMU) $(QEMUOPTS)

# 调试目标：启动带GDB调试的QEMU
debug: $(ELFKernel) .gdbinit
	$(QEMU) $(QEMUOPTS) -S $(QEMUGDB)

else
run debug:
	@echo "PLATFORM=vf2: use U-Boot booti"
	@exit 1
endif

# 构建目标：创建输出目录并编译内核
ifeq ($(PLATFORM),vf2)
build: $(NakedKernel)
endif
ifeq ($(LAB7),1)
build: $(TARGET) $(ELFKernel) $(DISKIMG)
else
build: $(TARGET) $(ELFKernel)
endif

ifeq ($(LAB9),1)
$(DISKIMG): $(MKFSPath)/mkfs.c $(MKFSPath)/mkfs.h $(USER_TEST_ELF) | $(TARGET)
	gcc -std=gnu11 -Wall -Werror -Wno-error=unused-but-set-variable -I. -o $(TARGET)/mkfs/mkfs $(MKFSPath)/mkfs.c
	$(TARGET)/mkfs/mkfs $@ $(USER_TEST_ELF)
else
$(DISKIMG): $(MKFSPath)/mkfs.c $(MKFSPath)/mkfs.h | $(TARGET)
	gcc -std=gnu11 -Wall -Werror -Wno-error=unused-but-set-variable -I. -o $(TARGET)/mkfs/mkfs $(MKFSPath)/mkfs.c
	$(TARGET)/mkfs/mkfs $@
endif

# 创建输出目录结构（如果不存在）
.PHONY: $(TARGET)
$(TARGET):
	@mkdir -p $(TARGET)/kernel
	@mkdir -p $(TARGET)/kernel/arch
	@mkdir -p $(TARGET)/kernel/boot
	@mkdir -p $(TARGET)/kernel/lock
	@mkdir -p $(TARGET)/kernel/lib
	@mkdir -p $(TARGET)/kernel/mem
	@mkdir -p $(TARGET)/kernel/trap
	@mkdir -p $(TARGET)/kernel/proc
	@mkdir -p $(TARGET)/kernel/fs
	@mkdir -p $(TARGET)/kernel/syscall
	@mkdir -p $(TARGET)/user
	@mkdir -p $(TARGET)/mkfs

# 编译规则：将汇编文件(.S)编译为目标文件(.o)
$(TARGET)/kernel/%.o: $(KernelPath)/%.S | $(TARGET)
	$(CC) $(CFLAGS) -c -o $@ $<

# 编译规则：将C文件(.c)编译为目标文件(.o)
$(TARGET)/kernel/%.o: $(KernelPath)/%.c | $(TARGET)
	$(CC) $(CFLAGS) -c -o $@ $<

# 编译用户态程序
$(TARGET)/user/test_%.o: $(UserPath)/test_%.c | $(TARGET)
	$(CC) $(CFLAGS) -Wno-main -c -o $@ $<

$(TARGET)/user/%.o: $(UserPath)/%.c | $(TARGET)
	$(CC) $(CFLAGS) -c -o $@ $<

# 链接测试程序ELF (main位于USER_BASE, 由user_test.ld保证, 没有单页限制)
$(TARGET)/user/%.elf: $(TARGET)/user/%.o $(USER_LIB_OBJ) $(USER_TEST_LD)
	$(LD) $(LDFLAGS) -s -T $(USER_TEST_LD) $< $(USER_LIB_OBJ) -o $@

$(TARGET)/user/user_context.o: tests/user_context.S | $(TARGET)
	$(CC) $(CFLAGS) -c -o $@ $<

# 链接生成用户程序ELF (main位于USER_BASE, 由user.ld保证)
$(ELFUser): $(UserOBJ) $(USER_LD)
	$(LD) $(LDFLAGS) -T $(USER_LD) $(UserOBJ) -o $@

# 转换成平坦二进制映像: 第一个字节就是USER_BASE处的指令
$(NakedUser): $(ELFUser)
	$(OBJCOPY) -O binary $< $@

# 转换成内核可以直接使用的数组
$(InitcodeHeader): $(NakedUser)
	xxd -i -n target_user_initcode $< > $@

# proc.c会#include initcode.h, 因此它必须等待initcode生成完毕
$(TARGET)/kernel/proc/proc.o: $(InitcodeHeader)

$(TARGET)/user/lab5_user.o: tests/lab5_user.c | $(TARGET)
	$(CC) $(CFLAGS) -c -o $@ $<

$(TARGET)/user/rr_context.o: tests/rr_context.S | $(TARGET)
	$(CC) $(CFLAGS) -c -o $@ $<

$(KERNEL_LD): kernel.ld $(TARGET)/build-config | $(TARGET)
	$(CC) -E -P -x c $(if $(filter vf2,$(PLATFORM)),-DVISIONFIVE2) $< -o $@

$(NakedKernel): $(ELFKernel)
	$(OBJCOPY) -O binary $< $@

# 链接生成内核ELF文件
$(ELFKernel): $(KernelOBJ) $(KERNEL_LD)
	$(LD) $(LDFLAGS) -T $(KERNEL_LD) $(KernelOBJ) -o $@

# 清理目标：删除输出目录和生成的头文件
.PHONY: clean
clean:
	rm -rf $(TARGET)
	rm -f $(InitcodeHeader)

# Lab9默认验收；旧实验保留各自测试入口。
test: test-lab9

test-lab9:
	python3 tests/test_lab9.py

test-lab6:
	python3 tests/test_lab6.py

test-lab5:
	python3 tests/test_lab5.py

test-lab4:
	python3 tests/test_lab4.py

test-lab3:
	python3 tests/test_lab4.py --lab3

.PHONY: build run clean debug test test-lab9 test-lab6 test-lab3 test-lab4 test-lab5

# 配置变化也必须重编译，避免测试宏或用户入口混入另一种镜像。
$(TARGET)/build-config: FORCE | $(TARGET)
	@printf '%s\n' '$(CC)' '$(LD)' '$(OBJCOPY)' '$(CFLAGS)' '$(LDFLAGS)' '$(CPUNUM)' > $@.tmp
	@cmp -s $@.tmp $@ || mv $@.tmp $@
	@rm -f $@.tmp

$(KernelOBJ) $(UserOBJ) $(USER_LIB_OBJ) $(USER_TEST_OBJ): $(TARGET)/build-config
FORCE:
.PHONY: FORCE

# GNU make 3.81按秒比较文件时间；配置快速切换时不能仅依赖stamp的mtime。
CONFIG_CHANGED := $(shell printf '%s\n' '$(CC)' '$(LD)' '$(OBJCOPY)' '$(CFLAGS)' '$(LDFLAGS)' '$(CPUNUM)' | cmp -s - $(TARGET)/build-config || echo yes)
ifeq ($(CONFIG_CHANGED),yes)
$(KernelOBJ) $(UserOBJ) $(USER_LIB_OBJ) $(USER_TEST_OBJ) $(USER_TEST_ELF) $(ELFUser) $(NakedUser) $(InitcodeHeader) $(ELFKernel) $(KERNEL_LD): FORCE
endif
