#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>

static const struct device *const temp_sensor = DEVICE_DT_GET(DT_NODELABEL(ds18b20));

int main(void)
{
    struct sensor_value temp;

    if (!device_is_ready(temp_sensor)) {
        printk("DS18B20 nicht bereit\n");
        return 0;
    }
    while (1) {
        if (sensor_sample_fetch(temp_sensor) == 0 &&
            sensor_channel_get(temp_sensor, SENSOR_CHAN_AMBIENT_TEMP, &temp) == 0) {
            printk("Temp: %d.%06d\n", temp.val1, temp.val2);
        } else {
            printk("Lesefehler\n");
        }
        k_msleep(2000);
    }
    return 0;
}
