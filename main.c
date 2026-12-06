#include "uart.h"
#include "printf.h"

void main(void) {
    unsigned long hartid;
    asm volatile("mv %0, tp" : "=r"(hartid));
    printf("cpu %d is booting!\n", (int)hartid);
    printf("char=%c decimal=%d hex=%x ptr=%p string=%s percent=%%\n",
            'A', -42, 0x2a, (unsigned long)main, "ok");

    while (1) {
        ;
    }
}
