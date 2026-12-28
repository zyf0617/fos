#include "mod.h"

// PLIC优先级寄存器是多核共享状态，只由boot hart初始化一次。
void plic_init(void)
{
    *(volatile uint32 *)PLIC_PRIORITY(UART_IRQ) = 1;
#if LAB7
#ifdef VISIONFIVE2
    *(volatile uint32 *)PLIC_PRIORITY(SDIO_IRQ) = 1;
#else
    *(volatile uint32 *)PLIC_PRIORITY(VIRTIO_IRQ) = 1;
#endif
#endif
}

// 为当前hart的S-mode context开启UART中断，并接受所有正优先级事件。
void plic_inithart(void)
{
    int hartid = mycpuid();
    assert(hartid >= FIRST_HART && hartid < NCPU, "plic_inithart: invalid hart id");

    for (int i = 0; i < 5; i++)
        *(volatile uint32 *)(PLIC_SENABLE(hartid) + 4 * i) = 0;
    if ((uint64)hartid == boot_hartid)
    {
        *(volatile uint32 *)(PLIC_SENABLE(hartid) + 4 * (UART_IRQ / 32)) |=
            (1u << (UART_IRQ % 32));
#if LAB7
#ifdef VISIONFIVE2
        *(volatile uint32 *)(PLIC_SENABLE(hartid) + 4 * (SDIO_IRQ / 32)) |=
            (1u << (SDIO_IRQ % 32));
#else
        *(volatile uint32 *)(PLIC_SENABLE(hartid) + 4 * (VIRTIO_IRQ / 32)) |=
            (1u << (VIRTIO_IRQ % 32));
#endif
#endif
    }
    *(volatile uint32 *)PLIC_SPRIORITY(hartid) = 0;
}

int plic_claim(void)
{
    int hartid = mycpuid();
    return *(volatile uint32 *)PLIC_SCLAIM(hartid);
}

void plic_complete(int irq)
{
    int hartid = mycpuid();
    *(volatile uint32 *)PLIC_SCLAIM(hartid) = (uint32)irq;
}
