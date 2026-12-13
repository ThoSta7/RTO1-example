
#include <zephyr/kernel.h>

int main(void)
{
    while (1) {
        printk("Hello\n");
        k_msleep(500);
    }
}
