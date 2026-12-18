#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/version.h>
#include <linux/timekeeping.h>
#include <linux/printk.h>
#include <linux/workqueue.h>
#include <linux/delay.h>
#include <linux/slab.h>
#include <linux/random.h>
#include <linux/atomic.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("OS Lab Student");
MODULE_DESCRIPTION("TSU Lab 4: workqueue with long staged works");

#define PROC_NAME		"tsulab"
#define WQ_NAME			"tsulab_wq"
#define NUM_WORKS		6
#define MIN_STAGES		3
#define MAX_STAGES		8
#define MIN_ACTIVE		1
#define MAX_ACTIVE		3
#define STAGE_DELAY_MS		1000

struct lab_work {
	struct work_struct work;
	unsigned int id;
	unsigned int stages;
	unsigned int completed;
};

static struct proc_dir_entry *proc_file;
static struct workqueue_struct *lab_wq;
static atomic_t works_started = ATOMIC_INIT(0);
static atomic_t works_finished = ATOMIC_INIT(0);

static void lab_work_handler(struct work_struct *work)
{
	struct lab_work *lw = container_of(work, struct lab_work, work);
	unsigned int i;

	pr_info("tsulab: работа %u запущена (%u этапов)\n",
		lw->id, lw->stages);

	for (i = 1; i <= lw->stages; i++) {
		pr_info("tsulab: работа %u: этап %u/%u\n",
			lw->id, i, lw->stages);
		lw->completed = i;
		msleep(STAGE_DELAY_MS);
	}

	pr_info("tsulab: работа %u завершена\n", lw->id);
	atomic_inc(&works_finished);
	kfree(lw);
}

static int queue_one_work(unsigned int id, unsigned int stages)
{
	struct lab_work *lw;

	lw = kmalloc(sizeof(*lw), GFP_KERNEL);
	if (!lw)
		return -ENOMEM;

	lw->id = id;
	lw->stages = stages;
	lw->completed = 0;

	INIT_WORK(&lw->work, lab_work_handler);

	atomic_inc(&works_started);
	if (!queue_work(lab_wq, &lw->work)) {
		atomic_dec(&works_started);
		kfree(lw);
		return -EEXIST;
	}

	pr_info("tsulab: работа %u поставлена в очередь (%u этапов)\n",
		id, stages);
	return 0;
}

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
			  "Время работы системы: %lld секунд\n",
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
	unsigned int i;
	unsigned int stages;
	unsigned int max_active;
	int ret;

	max_active = MIN_ACTIVE +
		     (get_random_u32() % (MAX_ACTIVE - MIN_ACTIVE + 1));

	lab_wq = alloc_workqueue(WQ_NAME, WQ_UNBOUND, max_active);
	if (!lab_wq) {
		pr_err("tsulab: не удалось создать очередь работ\n");
		return -ENOMEM;
	}

	proc_file = proc_create(PROC_NAME, 0644, NULL, &proc_file_ops);
	if (!proc_file) {
		pr_err("tsulab: не удалось создать /proc/%s\n", PROC_NAME);
		destroy_workqueue(lab_wq);
		lab_wq = NULL;
		return -ENOMEM;
	}

	pr_info("Welcome to the Tomsk State University\n");
	pr_info("tsulab: очередь создана, одновременно выполняемых работ: %u\n",
		max_active);

	for (i = 1; i <= NUM_WORKS; i++) {
		stages = MIN_STAGES +
			 (get_random_u32() % (MAX_STAGES - MIN_STAGES + 1));
		ret = queue_one_work(i, stages);
		if (ret)
			pr_err("tsulab: не удалось поставить работу %u\n", i);
	}

	pr_info("tsulab: загрузка завершена, работы выполняются в фоне\n");
	return 0;
}

static void __exit tsulab_exit(void)
{
	int started;
	int finished;

	if (proc_file) {
		proc_remove(proc_file);
		proc_file = NULL;
	}

	if (lab_wq) {
		pr_info("tsulab: ожидание завершения работ...\n");
		flush_workqueue(lab_wq);
		destroy_workqueue(lab_wq);
		lab_wq = NULL;
	}

	started = atomic_read(&works_started);
	finished = atomic_read(&works_finished);

	pr_info("tsulab: поставлено работ: %d, завершено: %d, отменено: %d\n",
		started, finished, started - finished);
	pr_info("Tomsk State University forever!\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);