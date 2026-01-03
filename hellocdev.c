#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/cdev.h>
#include <linux/slab.h>
#include <linux/i2c.h>
#include <linux/version.h>
#include <linux/uaccess.h>
#include <linux/delay.h>

#define DRIVER_NAME "bmp280"
#define DRIVER_CLASS "bmp280Class"

static struct i2c_adapter * si_i2c_adapter = NULL;
static struct i2c_client * si7021_i2c_client = NULL;

MODULE_LICENSE("GPL");
MODULE_AUTHOR("taketook");
MODULE_DESCRIPTION("simple character device");

/* Defines for device identification */ 
#define I2C_BUS_AVAILABLE	1		/* The I2C Bus available on the raspberry */
#define SLAVE_DEVICE_NAME	"SI7021"	/* Device and Driver Name */
#define BMP280_SLAVE_ADDRESS	0x40		/* BMP280 I2C address */


static const struct i2c_device_id si_id[] = {
		{ SLAVE_DEVICE_NAME, 0 }, 
		{ }
};

static struct i2c_driver si_driver = {
	.driver = {
		.name = SLAVE_DEVICE_NAME,
		.owner = THIS_MODULE
	}
};

static struct i2c_board_info si_i2c_board_info = {
	I2C_BOARD_INFO(SLAVE_DEVICE_NAME, BMP280_SLAVE_ADDRESS)
};

/* Variables for temperature calculation */
static int si7021_read_id(void) {
	u8 cmd[2] = {0xFA, 0x0F};
	u8 buf[8];
	int ret;

	ret = i2c_master_send(si7021_i2c_client, cmd, 2);
	if (ret != 2) {
		pr_err("ID cmd send failed: %d\n", ret);
		return -EIO;
	}
	
	msleep(10);

	/* READ: 8 bytes */
	ret = i2c_master_recv(si7021_i2c_client, buf, 8);
	if (ret != 8) {
		pr_err("ID read failed: %d\n", ret);
		return -EIO;
	}

	pr_info("ID: %02x %02x %02x %02x\n", buf[0], buf[2], buf[4], buf[6]);
	
	return 0;
}

//s32 dig_T1, dig_T2, dig_T3;

s32 read_temperature(void) {
	u8 cmd;
	u8 buf[3];
	u16 raw_value;
	int ret;

	cmd = 0xF3;
	ret = i2c_master_send(si7021_i2c_client, &cmd, 1);
	if (ret < 0) {
		pr_err("Start temperature meas send failed: %d\n", ret);
		return -EIO;
	}
	
	msleep(100);

	ret = i2c_master_recv(si7021_i2c_client, buf, 3);
	if (ret != 3) {
		pr_err("temperature read failed: %d\n", ret);
		return -EIO;
	}
	
	raw_value = ((buf[0] << 8) | buf[1]) & 0xFFFC;
	s64 temperature_value = ((s64) 175720 * raw_value ) >> 16;
	temperature_value -= 46850;

	return temperature_value;
}

s32 read_humidity(void) {
	u8 cmd;
	u8 buf[3];
	u16 raw_value;
	int ret;

	cmd = 0xF5;
	ret = i2c_master_send(si7021_i2c_client, &cmd, 1);
	if (ret < 0) {
		pr_err("Start temperature meas send failed: %d\n", ret);
		return -EIO;
	}
	
	msleep(50);

	ret = i2c_master_recv(si7021_i2c_client, buf, 3);
	if (ret != 3) {
		pr_err("temperature read failed: %d\n", ret);
		return -EIO;
	}
	
	raw_value = ((buf[0] << 8) | buf[1]) & 0xFFFC;
	s64 humidity_value = ((s64) 125000 * raw_value ) >> 16;
	humidity_value -= 6000;
	return humidity_value;
}

static dev_t dev_nr;
static struct cdev my_cdev;
static struct class *my_class;
static char *chrdev_name = "hello_cdev";

static ssize_t read_func (struct file *f, char __user *user_buffer, size_t count, loff_t *offs) {
	int to_copy, not_copied, delta;
	char out_string[40];
	int temperature, humidity;

	/* Get amount of bytes to copy */
	to_copy = min(sizeof(out_string), count);

	/* Get temperature */
	temperature = read_temperature();
	humidity = read_humidity();
	snprintf(out_string, sizeof(out_string), "T=%d.%d H=%d.%d\n", temperature/1000, temperature%1000, humidity/1000, humidity%1000);

	/* Copy Data to user */
	not_copied = copy_to_user(user_buffer, out_string, to_copy);

	/* Calculate delta */
	delta = to_copy - not_copied;

	return delta;
}


static int open_func(struct inode *inode, struct file *f) {
	pr_info("Opening chardevice");
	return 0;	
}

static int release_func(struct inode *inode, struct file *f) {
	pr_info("%s - file closed \n", chrdev_name);
	return 0;
}


static struct file_operations fops = {
	.read = read_func,
	.open = open_func,
	.release = release_func
};

static int __init lkp_init(void) {
	int status;
	int ret = -1;
#ifdef STATIC_DEVNR
	dev_nr = STATIC_DEVNR;
	status = register_chrdev_region(dev_nr, MINORMASK + 1, chrdev_name);
#else
	status = alloc_chrdev_region(&dev_nr, 0, MINORMASK + 1, chrdev_name);
#endif
	if (status) {
		pr_err("%s - error reserving the region of device numbers\n", chrdev_name);
		return status;
	}
	cdev_init(&my_cdev, &fops);
	my_cdev.owner = THIS_MODULE;

	status = cdev_add(&my_cdev, dev_nr, MINORMASK + 1);
	printk("Hello world, start of kernel module\n");
	// major = register_chrdev(0, chrdev_name, &fops);
	if (status) {
		pr_err("Error register char device\n");
		goto free_devnr;
	}

	my_class = class_create("my_class");
	if (!my_class) {
		pr_err("%s - couldn\'t create class my_class\n ", chrdev_name);
		status = ENOMEM;
		goto delete_cdev;
	}

	if (!device_create(my_class, NULL, dev_nr, NULL, "hello%d", 0)) {
		pr_err("%s - couldn\'t create device file\n ", chrdev_name);
		status = ENOMEM;
		goto delete_class;
	}

	si_i2c_adapter = i2c_get_adapter(I2C_BUS_AVAILABLE);

	if (si_i2c_adapter != NULL) {
		si7021_i2c_client = i2c_new_client_device(si_i2c_adapter, &si_i2c_board_info);
		if (si7021_i2c_client != NULL) {
			if(i2c_add_driver(&si_driver) != -1) {
				ret = 0;
			} else {
				pr_err("Can\'t add driver ...\n");
			}
		}
		i2c_put_adapter(si_i2c_adapter);
	}
	pr_info("SI7021 Driver added");

	/* Read chip ID */
	if (si7021_read_id() != 0) {
		pr_err("Cannot get chip id");
	} 
	
	u8 cmd = 0xFE;
	ret = i2c_master_send(si7021_i2c_client, &cmd, 1);
	if (ret < 0) {
		pr_err("Reset state send failed: %d\n", ret);
		return -EIO;
	}
	msleep(50);
	return 0;	

delete_class:
	class_unregister(my_class);
	class_destroy(my_class);
delete_cdev:
	cdev_del(&my_cdev);
free_devnr:
	unregister_chrdev_region(dev_nr, MINORMASK + 1);
	return status;
}

static void __exit lkp_cleanup(void) {
	i2c_unregister_device(si7021_i2c_client);
	i2c_del_driver(&si_driver);
	device_destroy(my_class, dev_nr);
	class_unregister(my_class);
	class_destroy(my_class);
	cdev_del(&my_cdev);
	unregister_chrdev_region(dev_nr, MINORMASK + 1);
    	printk("End of kernel module, goodye\n");
}

module_init(lkp_init);
module_exit(lkp_cleanup);
