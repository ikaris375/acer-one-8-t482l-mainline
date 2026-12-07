// SPDX-License-Identifier: GPL-2.0
/*
 * Restricted legacy ION ioctl endpoint for DMA-BUF heap users.
 *
 * This device only supplies the heap discovery and client-name requests used
 * while opening the MTK gralloc HAL. The companion userspace adapter performs
 * allocations through /dev/dma_heap/system and returns DMA-BUF FDs.
 */
#include <linux/compat.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/ioctl.h>
#include <linux/kernel.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/uaccess.h>

#define ION_COMPAT_MAGIC 'I'
#define ION_COMPAT_CMD_SYSTEM 0
#define ION_COMPAT_SYS_SET_CLIENT_NAME 4
#define ION_COMPAT_HEAP_SYSTEM 0

struct ion_compat_handle_data {
	__s32 handle;
};

struct ion_compat_custom_data {
	__u32 command;
	unsigned long argument;
};

struct ion_compat_custom_data32 {
	__u32 command;
	__u32 argument;
};

struct ion_compat_heap_data {
	char name[32];
	__u32 type;
	__u32 heap_id;
	__u32 reserved[3];
};

struct ion_compat_heap_query {
	__u32 count;
	__u32 reserved0;
	__u64 heaps;
	__u32 reserved[2];
};

#define ION_COMPAT_IOC_FREE \
	_IOWR(ION_COMPAT_MAGIC, 1, struct ion_compat_handle_data)
#define ION_COMPAT_IOC_CUSTOM \
	_IOWR(ION_COMPAT_MAGIC, 6, struct ion_compat_custom_data)
#define ION_COMPAT_IOC_HEAP_QUERY \
	_IOWR(ION_COMPAT_MAGIC, 8, struct ion_compat_heap_query)

static long ion_compat_heap_query(unsigned long arg)
{
	struct ion_compat_heap_query query;
	struct ion_compat_heap_data heap = {
		.name = "system",
		.type = ION_COMPAT_HEAP_SYSTEM,
		.heap_id = 0,
	};
	__u32 capacity;

	if (copy_from_user(&query, (void __user *)arg, sizeof(query)))
		return -EFAULT;
	if (query.reserved0 || query.reserved[0] || query.reserved[1])
		return -EINVAL;

	if (!query.heaps) {
		query.count = 1;
	} else {
		capacity = query.count;
		if (!capacity)
			return -EINVAL;
		if (copy_to_user(u64_to_user_ptr(query.heaps), &heap,
				 sizeof(heap)))
			return -EFAULT;
		query.count = 1;
	}

	if (copy_to_user((void __user *)arg, &query, sizeof(query)))
		return -EFAULT;

	return 0;
}

static long ion_compat_custom(__u32 command, unsigned long argument)
{
	__u32 system_command;

	if (command != ION_COMPAT_CMD_SYSTEM)
		return -ENOTTY;
	if (copy_from_user(&system_command, (void __user *)argument,
			   sizeof(system_command)))
		return -EFAULT;
	if (system_command == ION_COMPAT_SYS_SET_CLIENT_NAME)
		return 0;

	return -ENOTTY;
}

static long ion_compat_ioctl(struct file *file, unsigned int command,
			     unsigned long arg)
{
	struct ion_compat_custom_data custom;

	if (_IOC_TYPE(command) != ION_COMPAT_MAGIC)
		return -ENOTTY;

	switch (_IOC_NR(command)) {
	case _IOC_NR(ION_COMPAT_IOC_FREE):
		/* Legacy gralloc probes this before querying available heaps. */
		return -ENOTTY;
	case _IOC_NR(ION_COMPAT_IOC_HEAP_QUERY):
		return ion_compat_heap_query(arg);
	case _IOC_NR(ION_COMPAT_IOC_CUSTOM):
		if (copy_from_user(&custom, (void __user *)arg,
				   sizeof(custom)))
			return -EFAULT;
		return ion_compat_custom(custom.command, custom.argument);
	default:
		return -ENOTTY;
	}
}

#ifdef CONFIG_COMPAT
static long ion_compat_compat_ioctl(struct file *file, unsigned int command,
				    unsigned long arg)
{
	struct ion_compat_custom_data32 custom;

	if (_IOC_TYPE(command) != ION_COMPAT_MAGIC)
		return -ENOTTY;

	switch (_IOC_NR(command)) {
	case _IOC_NR(ION_COMPAT_IOC_FREE):
		return -ENOTTY;
	case _IOC_NR(ION_COMPAT_IOC_HEAP_QUERY):
		return ion_compat_heap_query((unsigned long)compat_ptr(arg));
	case _IOC_NR(ION_COMPAT_IOC_CUSTOM):
		if (copy_from_user(&custom, compat_ptr(arg), sizeof(custom)))
			return -EFAULT;
		return ion_compat_custom(custom.command,
					 (unsigned long)compat_ptr(custom.argument));
	default:
		return -ENOTTY;
	}
}
#endif

static const struct file_operations ion_compat_fops = {
	.owner = THIS_MODULE,
	.unlocked_ioctl = ion_compat_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl = ion_compat_compat_ioctl,
#endif
	.llseek = no_llseek,
};

static struct miscdevice ion_compat_device = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "ion",
	.mode = 0666,
	.fops = &ion_compat_fops,
};

module_misc_device(ion_compat_device);

MODULE_DESCRIPTION("Restricted legacy ION discovery compatibility for DMA-BUF heaps");
MODULE_LICENSE("GPL");
