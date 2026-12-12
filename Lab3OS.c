#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/version.h>
#include <linux/timekeeping.h>
#include <linux/printk.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("OS Lab Student");
MODULE_DESCRIPTION("TSU Lab module: creates /proc/tsulab with system uptime");

#define PROC_NAME "tsulab"

static struct proc_dir_entry *proc_file;

static ssize_t procfile_read(struct file *file, char __user *buffer,
			     size_t buffer_length, loff_t *offset)
{
	char message[128];
	size_t length;
	time64_t uptime_sec;

	if (*offset != 0)
		return 0;

	uptime_sec = ktime_get_boottime_seconds();

	length = snprintf(message, sizeof(message),
			  "System uptime: %lld seconds\n",
			  (long long)uptime_sec);

	if (length > buffer_length)
		length = buffer_length;

	if (copy_to_user(buffer, message, length))
		return -EFAULT;

	*offset += length;
	return length;
}

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 6, 0)
static const struct proc_ops proc_file_ops = {
	.proc_read = procfile_read,
};
#else
static const struct file_operations proc_file_ops = {
	.owner = THIS_MODULE,
	.read  = procfile_read,
};
#endif

static int __init tsulab_init(void)
{
	proc_file = proc_create(PROC_NAME, 0644, NULL, &proc_file_ops);
	if (!proc_file) {
		pr_err("tsulab: failed to create /proc/%s\n", PROC_NAME);
		return -ENOMEM;
	}

	pr_info("Welcome to the Tomsk State University\n");
	return 0;
}

static void __exit tsulab_exit(void)
{
	proc_remove(proc_file);
	pr_info("Tomsk State University forever!\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);