#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/mutex.h>
#include <linux/string.h>

#include "base_convert_ioctl.h"

#define DEVICE_NAME "base_convert"
#define CLASS_NAME  "bc_class"
#define PROC_NAME   "base_convert_stats"
#define BUF_SIZE    128

struct base_convert_dev {
    char input_buf[BUF_SIZE];
    char output_buf[BUF_SIZE];
    int from_base;
    int to_base;
    int convert_count;
    size_t output_len;
    struct mutex lock;
};

static dev_t dev_num;
static struct cdev bc_cdev;
static struct class *bc_class = NULL;
static struct device *bc_device = NULL;
static struct proc_dir_entry *bc_proc = NULL;

static struct base_convert_dev bc_dev;

/* ===== Prototype nhóm helper ===== */
static int is_valid_base(int base);
static int char_to_val(char c);
static int parse_input_to_decimal(const char *str, int base, unsigned int *value);
static void decimal_to_base(unsigned int value, int base, char *out);
static int perform_conversion(struct base_convert_dev *dev);

/* ===== Prototype file operations ===== */
static int bc_open(struct inode *inode, struct file *file);
static int bc_release(struct inode *inode, struct file *file);
static ssize_t bc_read(struct file *file, char __user *buf, size_t len, loff_t *offset);
static ssize_t bc_write(struct file *file, const char __user *buf, size_t len, loff_t *offset);
static long bc_ioctl(struct file *file, unsigned int cmd, unsigned long arg);

/* ===== Prototype proc ===== */
static int bc_proc_show(struct seq_file *m, void *v);
static int bc_proc_open(struct inode *inode, struct file *file);

/* ===== File operations cho device ===== */
static const struct file_operations bc_fops = {
    .owner          = THIS_MODULE,
    .open           = bc_open,
    .release        = bc_release,
    .read           = bc_read,
    .write          = bc_write,
    .unlocked_ioctl = bc_ioctl,
};

/* ===== Proc operations cho /proc ===== */
static const struct proc_ops bc_proc_fops = {
    .proc_open    = bc_proc_open,
    .proc_read    = seq_read,
    .proc_lseek   = seq_lseek,
    .proc_release = single_release,
};

/* =========================================================
 * Helper functions
 * =========================================================
 */
static int is_valid_base(int base)
{
    return (base == 2 || base == 8 || base == 10 || base == 16);
}

static int char_to_val(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';

    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;

    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;

    return -1;
}

static int parse_input_to_decimal(const char *str, int base, unsigned int *value)
{
    unsigned int result = 0;
    int digit;

    if (!str || !value)
        return -EINVAL;

    if (*str == '\0')
        return -EINVAL;

    while (*str) {
        if (*str == '\n' || *str == '\r')
            break;

        digit = char_to_val(*str);
        if (digit < 0)
            return -EINVAL;

        if (digit >= base)
            return -EINVAL;

        result = result * base + digit;
        str++;
    }

    *value = result;
    return 0;
}

static void decimal_to_base(unsigned int value, int base, char *out)
{
    char temp[BUF_SIZE];
    int i = 0, j = 0;

    if (!out)
        return;

    if (value == 0) {
        out[0] = '0';
        out[1] = '\0';
        return;
    }

    while (value > 0 && i < BUF_SIZE - 1) {
        int rem = value % base;

        if (rem < 10)
            temp[i++] = '0' + rem;
        else
            temp[i++] = 'A' + (rem - 10);

        value /= base;
    }

    while (i > 0)
        out[j++] = temp[--i];

    out[j] = '\0';
}

static int perform_conversion(struct base_convert_dev *dev)
{
    unsigned int decimal_value;
    int ret;

    if (!dev)
        return -EINVAL;

    if (!is_valid_base(dev->from_base) || !is_valid_base(dev->to_base))
        return -EINVAL;

    ret = parse_input_to_decimal(dev->input_buf, dev->from_base, &decimal_value);
    if (ret)
        return ret;

    decimal_to_base(decimal_value, dev->to_base, dev->output_buf);
    dev->output_len = strlen(dev->output_buf);
    dev->convert_count++;

    return 0;
}

/* =========================================================
 * File operations
 * =========================================================
 */
static int bc_open(struct inode *inode, struct file *file)
{
    printk(KERN_INFO "base_convert: device opened\n");
    return 0;
}

static int bc_release(struct inode *inode, struct file *file)
{
    printk(KERN_INFO "base_convert: device closed\n");
    return 0;
}

static ssize_t bc_read(struct file *file, char __user *buf, size_t len, loff_t *offset)
{
    size_t bytes_to_copy;
    ssize_t ret;


    mutex_lock(&bc_dev.lock);

    if (bc_dev.output_len == 0) {
        mutex_unlock(&bc_dev.lock);
        return 0;
    }

    bytes_to_copy = (len < bc_dev.output_len) ? len : bc_dev.output_len;

    if (copy_to_user(buf, bc_dev.output_buf, bytes_to_copy)) {
        mutex_unlock(&bc_dev.lock);
        return -EFAULT;
    }

    *offset += bytes_to_copy;
    ret = bytes_to_copy;

    mutex_unlock(&bc_dev.lock);
    return ret;
}

static ssize_t bc_write(struct file *file, const char __user *buf, size_t len, loff_t *offset)
{
    size_t bytes_to_copy;
    int ret;

    if (len == 0)
        return -EINVAL;

    if (len >= BUF_SIZE)
        return -EINVAL;

    bytes_to_copy = len;

    mutex_lock(&bc_dev.lock);

    memset(bc_dev.input_buf, 0, BUF_SIZE);
    memset(bc_dev.output_buf, 0, BUF_SIZE);
    bc_dev.output_len = 0;

    if (copy_from_user(bc_dev.input_buf, buf, bytes_to_copy)) {
        mutex_unlock(&bc_dev.lock);
        return -EFAULT;
    }

    bc_dev.input_buf[bytes_to_copy] = '\0';

    if (bytes_to_copy > 0 && bc_dev.input_buf[bytes_to_copy - 1] == '\n')
        bc_dev.input_buf[bytes_to_copy - 1] = '\0';

    ret = perform_conversion(&bc_dev);
    if (ret) {
        snprintf(bc_dev.output_buf, BUF_SIZE, "ERROR");
        bc_dev.output_len = strlen(bc_dev.output_buf);
        mutex_unlock(&bc_dev.lock);
        return ret;
    }

    mutex_unlock(&bc_dev.lock);

    return bytes_to_copy;
}

static long bc_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    int value;

    switch (cmd) {
    case IOCTL_SET_FROM_BASE:
        if (copy_from_user(&value, (int __user *)arg, sizeof(int)))
            return -EFAULT;

        if (!is_valid_base(value))
            return -EINVAL;

        mutex_lock(&bc_dev.lock);
        bc_dev.from_base = value;
        mutex_unlock(&bc_dev.lock);

        printk(KERN_INFO "base_convert: from_base set to %d\n", value);
        break;

    case IOCTL_SET_TO_BASE:
        if (copy_from_user(&value, (int __user *)arg, sizeof(int)))
            return -EFAULT;

        if (!is_valid_base(value))
            return -EINVAL;

        mutex_lock(&bc_dev.lock);
        bc_dev.to_base = value;
        mutex_unlock(&bc_dev.lock);

        printk(KERN_INFO "base_convert: to_base set to %d\n", value);
        break;

    case IOCTL_GET_CONVERT_CNT:
        mutex_lock(&bc_dev.lock);
        value = bc_dev.convert_count;
        mutex_unlock(&bc_dev.lock);

        if (copy_to_user((int __user *)arg, &value, sizeof(int)))
            return -EFAULT;
        break;

    case IOCTL_RESET_STATS:
        mutex_lock(&bc_dev.lock);
        bc_dev.convert_count = 0;
        mutex_unlock(&bc_dev.lock);

        printk(KERN_INFO "base_convert: statistics reset\n");
        break;

    default:
        return -ENOTTY;
    }

    return 0;
}

/* =========================================================
 * Proc functions
 * =========================================================
 */
static int bc_proc_show(struct seq_file *m, void *v)
{
    mutex_lock(&bc_dev.lock);

    seq_printf(m, "Base Convert Driver Statistics\n");
    seq_printf(m, "------------------------------\n");
    seq_printf(m, "From base      : %d\n", bc_dev.from_base);
    seq_printf(m, "To base        : %d\n", bc_dev.to_base);
    seq_printf(m, "Convert count  : %d\n", bc_dev.convert_count);
    seq_printf(m, "Last input     : %s\n",
               bc_dev.input_buf[0] ? bc_dev.input_buf : "(none)");
    seq_printf(m, "Last output    : %s\n",
               bc_dev.output_buf[0] ? bc_dev.output_buf : "(none)");

    mutex_unlock(&bc_dev.lock);
    return 0;
}

static int bc_proc_open(struct inode *inode, struct file *file)
{
    return single_open(file, bc_proc_show, NULL);
}

/* =========================================================
 * Module init / exit
 * =========================================================
 */
static int __init bc_init(void)
{
    int ret;

    memset(&bc_dev, 0, sizeof(bc_dev));
    bc_dev.from_base = 10;
    bc_dev.to_base = 2;
    bc_dev.convert_count = 0;
    bc_dev.output_len = 0;
    mutex_init(&bc_dev.lock);

    ret = alloc_chrdev_region(&dev_num, 0, 1, DEVICE_NAME);
    if (ret < 0) {
        printk(KERN_ERR "base_convert: alloc_chrdev_region failed\n");
        return ret;
    }

    cdev_init(&bc_cdev, &bc_fops);
    bc_cdev.owner = THIS_MODULE;

    ret = cdev_add(&bc_cdev, dev_num, 1);
    if (ret < 0) {
        printk(KERN_ERR "base_convert: cdev_add failed\n");
        unregister_chrdev_region(dev_num, 1);
        return ret;
    }

    bc_class = class_create(CLASS_NAME);
    if (IS_ERR(bc_class)) {
        printk(KERN_ERR "base_convert: class_create failed\n");
        cdev_del(&bc_cdev);
        unregister_chrdev_region(dev_num, 1);
        return PTR_ERR(bc_class);
    }

    bc_device = device_create(bc_class, NULL, dev_num, NULL, DEVICE_NAME);
    if (IS_ERR(bc_device)) {
        printk(KERN_ERR "base_convert: device_create failed\n");
        class_destroy(bc_class);
        cdev_del(&bc_cdev);
        unregister_chrdev_region(dev_num, 1);
        return PTR_ERR(bc_device);
    }

    bc_proc = proc_create(PROC_NAME, 0, NULL, &bc_proc_fops);
    if (!bc_proc) {
        printk(KERN_ERR "base_convert: proc_create failed\n");
        device_destroy(bc_class, dev_num);
        class_destroy(bc_class);
        cdev_del(&bc_cdev);
        unregister_chrdev_region(dev_num, 1);
        return -ENOMEM;
    }

    printk(KERN_INFO "base_convert: driver loaded successfully\n");
    printk(KERN_INFO "base_convert: major=%d minor=%d\n", MAJOR(dev_num), MINOR(dev_num));
    printk(KERN_INFO "base_convert: device=/dev/%s\n", DEVICE_NAME);
    printk(KERN_INFO "base_convert: proc=/proc/%s\n", PROC_NAME);

    return 0;
}

static void __exit bc_exit(void)
{
    if (bc_proc)
        proc_remove(bc_proc);

    if (bc_device)
        device_destroy(bc_class, dev_num);

    if (bc_class)
        class_destroy(bc_class);

    cdev_del(&bc_cdev);
    unregister_chrdev_region(dev_num, 1);

    printk(KERN_INFO "base_convert: driver unloaded\n");
}

module_init(bc_init);
module_exit(bc_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("vanh");
MODULE_DESCRIPTION("Base conversion character device driver with ioctl and procfs");
MODULE_VERSION("1.0");