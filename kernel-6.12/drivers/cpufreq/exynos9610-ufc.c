// SPDX-License-Identifier: GPL-2.0-only

#define pr_fmt(fmt)	KBUILD_MODNAME ": " fmt

#include <linux/cpufreq.h>
#include <linux/cpumask.h>
#include <linux/init.h>
#include <linux/kobject.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/pm_qos.h>
#include <linux/slab.h>
#include <linux/sysfs.h>

#define SCALE_SIZE	2

enum exynos_ufc_ctrl_type {
	PM_QOS_MIN_LIMIT = 0,
	PM_QOS_MIN_WO_BOOST_LIMIT,
	PM_QOS_MAX_LIMIT,
	TYPE_END
};

struct exynos_ufc_ctrl {
	bool			present;
	u32			*limit_freq;
};

struct exynos_ufc_domain {
	struct cpumask		cpus;
	unsigned int		cpu;
	unsigned int		min_freq;
	unsigned int		max_freq;
	unsigned int		user_boost;
	unsigned int		user_default_qos;

	unsigned int		nr_freq;
	unsigned int		*freqs;

	struct exynos_ufc_ctrl	ctrl[TYPE_END];

	struct freq_qos_request	min_req;
	struct freq_qos_request	min_wo_boost_req;
	struct freq_qos_request	max_req;
	s32			user_min;
	s32			user_min_wo_boost;
	s32			user_max;
};

static struct exynos_ufc_domain *ufc_domains;
static unsigned int ufc_ndomains;
static DEFINE_MUTEX(ufc_sysfs_lock);

struct exynos_ufc_req_state {
	int			last_min_input;
	int			last_min_wo_boost_input;
	int			last_max_input;
} ufc_req = {
	.last_min_input = -1,
	.last_min_wo_boost_input = -1,
	.last_max_input = -1,
};

static ssize_t show_cpufreq_table(struct kobject *kobj,
				  struct kobj_attribute *attr, char *buf)
{
	ssize_t count = 0;
	int i, scale = 0;

	mutex_lock(&ufc_sysfs_lock);
	for (i = ufc_ndomains - 1; i >= 0; i--, scale++) {
		struct exynos_ufc_domain *d = &ufc_domains[i];
		unsigned int j;

		for (j = 0; j < d->nr_freq; j++) {
			unsigned int freq = d->freqs[j];

			if (freq == CPUFREQ_ENTRY_INVALID)
				continue;

			if (count < PAGE_SIZE - 1)
				count += scnprintf(buf + count, PAGE_SIZE - count,
						   "%u ",
						   freq >> (scale * SCALE_SIZE));
		}
	}

	if (count)
		buf[count - 1] = '\n';
	mutex_unlock(&ufc_sysfs_lock);

	return count;
}

static ssize_t show_cpufreq_min_limit(struct kobject *kobj,
				      struct kobj_attribute *attr, char *buf)
{
	return snprintf(buf, PAGE_SIZE, "%d\n", ufc_req.last_min_input);
}

static ssize_t show_cpufreq_min_limit_wo_boost(struct kobject *kobj,
					       struct kobj_attribute *attr,
					       char *buf)
{
	return snprintf(buf, PAGE_SIZE, "%d\n",
			ufc_req.last_min_wo_boost_input);
}

static ssize_t show_cpufreq_max_limit(struct kobject *kobj,
				      struct kobj_attribute *attr, char *buf)
{
	return snprintf(buf, PAGE_SIZE, "%d\n", ufc_req.last_max_input);
}

static void ufc_qos_update(struct freq_qos_request *req, s32 *stored,
			   unsigned int freq)
{
	s32 value = (s32)freq;

	if (*stored == value && freq_qos_request_active(req))
		return;

	*stored = value;
	if (freq_qos_request_active(req))
		freq_qos_update_request(req, value);
}

static void ufc_set_min_req(struct exynos_ufc_domain *d, bool wo_boost,
			    unsigned int freq)
{
	if (wo_boost)
		ufc_qos_update(&d->min_wo_boost_req, &d->user_min_wo_boost,
			       freq);
	else
		ufc_qos_update(&d->min_req, &d->user_min, freq);
}

static void ufc_set_max_req(struct exynos_ufc_domain *d, unsigned int freq)
{
	ufc_qos_update(&d->max_req, &d->user_max, freq);
}

static unsigned int ufc_scaled_freq(int input, int scale)
{
	u64 freq = (u64)(u32)input << (scale * SCALE_SIZE);

	return freq > UINT_MAX ? UINT_MAX : (unsigned int)freq;
}

static int ufc_freq_index(const struct exynos_ufc_domain *d, unsigned int freq)
{
	unsigned int i;

	for (i = 0; i < d->nr_freq; i++)
		if (d->freqs[i] >= freq)
			return i;

	return d->nr_freq - 1;
}

static unsigned int ufc_limit_for(struct exynos_ufc_domain *d,
				  enum exynos_ufc_ctrl_type type,
				  unsigned int freq)
{
	struct exynos_ufc_ctrl *ctrl = &d->ctrl[type];
	int index;

	if (!ctrl->present || !ctrl->limit_freq)
		return 0;

	index = ufc_freq_index(d, freq);
	return ctrl->limit_freq[index];
}

static ssize_t ufc_store_min_limit(const char *buf, size_t count,
				   enum exynos_ufc_ctrl_type type,
				   int *last_input)
{
	struct exynos_ufc_domain *d;
	unsigned int req_limit_freq = 0;
	int input, scale = 0, i;
	bool set_max = false;
	bool set_limit = false;
	bool wo_boost = (type == PM_QOS_MIN_WO_BOOST_LIMIT);

	if (sscanf(buf, "%8d", &input) != 1)
		return -EINVAL;

	if (!ufc_ndomains) {
		pr_err("failed to get domains!\n");
		return -ENXIO;
	}

	mutex_lock(&ufc_sysfs_lock);
	*last_input = input;

	for (i = ufc_ndomains - 1; i >= 0; i--, scale++) {
		unsigned int freq;

		d = &ufc_domains[i];

		if (set_limit) {
			req_limit_freq = min(req_limit_freq, d->max_freq);
			ufc_set_min_req(d, wo_boost, req_limit_freq);
			set_limit = false;
			continue;
		}

		if (set_max) {
			if (wo_boost) {
				ufc_set_min_req(d, wo_boost, 0);
				continue;
			}
			ufc_set_min_req(d, wo_boost, d->user_default_qos ?: d->min_freq);
			continue;
		}

		if (input < 0) {
			ufc_set_min_req(d, wo_boost, 0);
			continue;
		}

		freq = ufc_scaled_freq(input, scale);

		if (freq < d->min_freq) {
			ufc_set_min_req(d, wo_boost, 0);
			continue;
		}

		req_limit_freq = ufc_limit_for(d, type, freq);
		if (req_limit_freq)
			set_limit = true;

		freq = min(freq, d->max_freq);
		ufc_set_min_req(d, wo_boost, freq);
		set_max = true;
	}

	mutex_unlock(&ufc_sysfs_lock);
	return count;
}

static ssize_t store_cpufreq_min_limit(struct kobject *kobj,
				       struct kobj_attribute *attr,
				       const char *buf, size_t count)
{
	return ufc_store_min_limit(buf, count, PM_QOS_MIN_LIMIT,
				   &ufc_req.last_min_input);
}

static ssize_t store_cpufreq_min_limit_wo_boost(struct kobject *kobj,
						struct kobj_attribute *attr,
						const char *buf, size_t count)
{
	return ufc_store_min_limit(buf, count, PM_QOS_MIN_WO_BOOST_LIMIT,
				   &ufc_req.last_min_wo_boost_input);
}

static ssize_t store_cpufreq_max_limit(struct kobject *kobj,
				       struct kobj_attribute *attr,
				       const char *buf, size_t count)
{
	struct exynos_ufc_domain *d;
	unsigned int req_limit_freq = 0;
	int input, scale = 0, i;
	bool set_max = false;
	bool set_limit = false;

	if (sscanf(buf, "%8d", &input) != 1)
		return -EINVAL;

	if (!ufc_ndomains) {
		pr_err("failed to get domains!\n");
		return -ENXIO;
	}

	mutex_lock(&ufc_sysfs_lock);
	ufc_req.last_max_input = input;

	for (i = ufc_ndomains - 1; i >= 0; i--, scale++) {
		unsigned int freq;

		d = &ufc_domains[i];

		if (set_limit) {
			req_limit_freq = max(req_limit_freq, d->min_freq);
			ufc_set_max_req(d, req_limit_freq);
			set_limit = false;
			continue;
		}

		if (set_max) {
			ufc_set_max_req(d, d->max_freq);
			continue;
		}

		if (input < 0) {
			ufc_set_max_req(d, d->max_freq);
			continue;
		}

		freq = ufc_scaled_freq(input, scale);

		req_limit_freq = ufc_limit_for(d, PM_QOS_MAX_LIMIT, freq);
		if (req_limit_freq)
			set_limit = true;

		if (freq < d->min_freq) {
			set_limit = false;
			ufc_set_max_req(d, d->min_freq);
			continue;
		}

		freq = max(freq, d->min_freq);
		freq = min(freq, d->max_freq);
		ufc_set_max_req(d, freq);

		set_max = true;
	}

	mutex_unlock(&ufc_sysfs_lock);
	return count;
}

static struct kobj_attribute cpufreq_table =
__ATTR(cpufreq_table, 0444, show_cpufreq_table, NULL);

static struct kobj_attribute cpufreq_min_limit =
__ATTR(cpufreq_min_limit, 0644,
       show_cpufreq_min_limit, store_cpufreq_min_limit);

static struct kobj_attribute cpufreq_min_limit_wo_boost =
__ATTR(cpufreq_min_limit_wo_boost, 0644,
       show_cpufreq_min_limit_wo_boost, store_cpufreq_min_limit_wo_boost);

static struct kobj_attribute cpufreq_max_limit =
__ATTR(cpufreq_max_limit, 0644,
       show_cpufreq_max_limit, store_cpufreq_max_limit);

static void __init init_sysfs(void)
{
	if (sysfs_create_file(power_kobj, &cpufreq_table.attr))
		pr_err("failed to create cpufreq_table node\n");

	if (sysfs_create_file(power_kobj, &cpufreq_min_limit.attr))
		pr_err("failed to create cpufreq_min_limit node\n");

	if (sysfs_create_file(power_kobj, &cpufreq_min_limit_wo_boost.attr))
		pr_err("failed to create cpufreq_min_limit_wo_boost node\n");

	if (sysfs_create_file(power_kobj, &cpufreq_max_limit.attr))
		pr_err("failed to create cpufreq_max_limit node\n");
}

static int ufc_build_freq_table(struct exynos_ufc_domain *d,
				struct cpufreq_policy *policy)
{
	struct cpufreq_frequency_table *pos;
	unsigned int n = 0, i;

	for (pos = policy->freq_table; pos &&
	     pos->frequency != CPUFREQ_TABLE_END; pos++)
		if (pos->frequency != CPUFREQ_ENTRY_INVALID)
			n++;

	if (!n)
		return -EINVAL;

	d->freqs = kcalloc(n, sizeof(*d->freqs), GFP_KERNEL);
	if (!d->freqs)
		return -ENOMEM;

	i = 0;
	for (pos = policy->freq_table; pos &&
	     pos->frequency != CPUFREQ_TABLE_END; pos++) {
		if (pos->frequency == CPUFREQ_ENTRY_INVALID)
			continue;
		d->freqs[i++] = pos->frequency;
	}

	for (i = 1; i < n; i++) {
		unsigned int key = d->freqs[i];
		int j = i - 1;

		while (j >= 0 && d->freqs[j] > key) {
			d->freqs[j + 1] = d->freqs[j];
			j--;
		}
		d->freqs[j + 1] = key;
	}

	d->nr_freq = n;
	d->min_freq = d->freqs[0];
	d->max_freq = d->freqs[n - 1];

	return 0;
}

static int ufc_parse_ctrl_table(struct device_node *dn,
				struct exynos_ufc_domain *d)
{
	u32 ctrl_type;
	int count, n, ret, i, j;
	u32 *table;

	if (of_property_read_u32(dn, "ctrl-type", &ctrl_type))
		return 0;

	if (ctrl_type >= TYPE_END) {
		pr_warn("%pOF: invalid ctrl-type %u\n", dn, ctrl_type);
		return 0;
	}

	if (d->ctrl[ctrl_type].present)
		return 0;

	count = of_property_count_u32_elems(dn, "table");
	if (count <= 0 || (count & 1)) {
		pr_err("%pOF: invalid ufc table size %d\n", dn, count);
		return 0;
	}
	n = count / 2;

	table = kcalloc(count, sizeof(*table), GFP_KERNEL);
	if (!table)
		return -ENOMEM;

	ret = of_property_read_u32_array(dn, "table", table, count);
	if (ret) {
		kfree(table);
		return ret;
	}

	d->ctrl[ctrl_type].limit_freq =
		kcalloc(d->nr_freq, sizeof(u32), GFP_KERNEL);
	if (!d->ctrl[ctrl_type].limit_freq) {
		kfree(table);
		return -ENOMEM;
	}

	for (i = 0; i < d->nr_freq; i++) {
		unsigned int freq = d->freqs[i];
		u32 limit = 0;

		for (j = 0; j < n; j++) {
			u32 master_freq = table[2 * j];
			u32 limit_freq = table[2 * j + 1];

			if (freq <= master_freq)
				limit = limit_freq;
			if (freq >= master_freq)
				break;
		}

		d->ctrl[ctrl_type].limit_freq[i] = limit;
		pr_info("Domain type-%u: master_freq %u kHz - limit_freq %u kHz\n",
			ctrl_type, freq, limit);
	}

	d->ctrl[ctrl_type].present = true;
	kfree(table);

	return 0;
}

static int ufc_parse_domain(struct device_node *dn, struct exynos_ufc_domain *d)
{
	struct device_node *child;
	struct cpufreq_policy *policy;
	const char *buf;
	u32 val;
	int ret;

	ret = of_property_read_string(dn, "shared-cpus", &buf);
	if (ret) {
		pr_err("%pOF: failed to get shared-cpus for ufc\n", dn);
		return ret;
	}

	ret = cpulist_parse(buf, &d->cpus);
	if (ret || cpumask_empty(&d->cpus)) {
		pr_err("%pOF: empty shared-cpus for ufc\n", dn);
		return -EINVAL;
	}

	if (!of_property_read_u32(dn, "user-default-qos", &val))
		d->user_default_qos = val;

	if (!of_property_read_u32(dn, "user-boost", &val))
		d->user_boost = val;

	d->cpu = cpumask_first(&d->cpus);
	policy = cpufreq_cpu_get(d->cpu);
	if (!policy) {
		pr_err("%pOF: no cpufreq policy for cpu%u\n", dn, d->cpu);
		return -ENODEV;
	}

	ret = ufc_build_freq_table(d, policy);
	if (ret) {
		pr_err("%pOF: failed to build frequency table for cpu%u\n",
		       dn, d->cpu);
		cpufreq_cpu_put(policy);
		return ret;
	}

	for_each_child_of_node(dn, child) {
		ret = ufc_parse_ctrl_table(child, d);
		if (ret) {
			of_node_put(child);
			break;
		}
	}
	cpufreq_cpu_put(policy);

	if (ret)
		return ret;

	d->user_min = d->min_freq;
	d->user_min_wo_boost = d->min_freq;
	d->user_max = d->max_freq;

	pr_info("Domain cpu%u: %u-%u kHz, user-default-qos %u, user-boost %u\n",
		d->cpu, d->min_freq, d->max_freq, d->user_default_qos,
		d->user_boost);

	return 0;
}

static int ufc_attach_domain(struct exynos_ufc_domain *d)
{
	struct cpufreq_policy *policy;
	int ret;

	policy = cpufreq_cpu_get(d->cpu);
	if (!policy)
		return -ENODEV;

	ret = freq_qos_add_request(&policy->constraints, &d->min_req,
				   FREQ_QOS_MIN, d->user_min);
	if (ret < 0)
		goto err_put;

	ret = freq_qos_add_request(&policy->constraints,
				   &d->min_wo_boost_req, FREQ_QOS_MIN,
				   d->user_min_wo_boost);
	if (ret < 0)
		goto err_min;

	ret = freq_qos_add_request(&policy->constraints, &d->max_req,
				   FREQ_QOS_MAX, d->user_max);
	if (ret < 0)
		goto err_min_wo_boost;

	cpufreq_cpu_put(policy);
	return 0;

err_min_wo_boost:
	freq_qos_remove_request(&d->min_wo_boost_req);
err_min:
	freq_qos_remove_request(&d->min_req);
err_put:
	cpufreq_cpu_put(policy);
	return ret;
}

static void ufc_detach_domain(struct exynos_ufc_domain *d)
{
	if (freq_qos_request_active(&d->max_req))
		freq_qos_remove_request(&d->max_req);
	if (freq_qos_request_active(&d->min_wo_boost_req))
		freq_qos_remove_request(&d->min_wo_boost_req);
	if (freq_qos_request_active(&d->min_req))
		freq_qos_remove_request(&d->min_req);
}

static void ufc_free_domain(struct exynos_ufc_domain *d)
{
	unsigned int i;

	for (i = 0; i < TYPE_END; i++)
		kfree(d->ctrl[i].limit_freq);
	kfree(d->freqs);
}

static int __init exynos9610_ufc_init(void)
{
	struct device_node *np, *child;
	struct exynos_ufc_domain *domains;
	unsigned int allocated, n = 0, i;
	int ret = 0;

	np = of_find_compatible_node(NULL, NULL, "samsung,exynos9610-ufc");
	if (!np)
		np = of_find_node_by_name(NULL, "cpufreq-ufc");
	if (!np)
		return 0;

	if (!of_device_is_available(np)) {
		of_node_put(np);
		return 0;
	}

	allocated = of_get_child_count(np);
	if (!allocated || allocated > 4) {
		pr_err("%pOF: invalid number of ufc domains %u\n", np,
		       allocated);
		of_node_put(np);
		return -EINVAL;
	}

	domains = kcalloc(allocated, sizeof(*domains), GFP_KERNEL);
	if (!domains) {
		of_node_put(np);
		return -ENOMEM;
	}

	for_each_available_child_of_node(np, child) {
		ret = ufc_parse_domain(child, &domains[n]);
		if (ret) {
			ufc_free_domain(&domains[n]);
			of_node_put(child);
			goto err_free;
		}
		n++;
	}

	if (!n) {
		ret = -ENODEV;
		goto err_free;
	}

	for (i = 1; i < n; i++) {
		struct exynos_ufc_domain key = domains[i];
		int j = i - 1;

		while (j >= 0 &&
		       cpumask_first(&domains[j].cpus) >
		       cpumask_first(&key.cpus)) {
			domains[j + 1] = domains[j];
			j--;
		}
		domains[j + 1] = key;
	}

	ufc_domains = domains;
	ufc_ndomains = n;

	for (i = 0; i < ufc_ndomains; i++) {
		ret = ufc_attach_domain(&ufc_domains[i]);
		if (ret) {
			pr_err("failed to attach ufc domain %u: %d\n", i, ret);
			while (i--)
				ufc_detach_domain(&ufc_domains[i]);
			ufc_ndomains = 0;
			goto err_free;
		}
	}

	init_sysfs();
	pr_info("Initialized Exynos UFC(User-Frequency-Ctrl) driver (%u domains)\n",
		ufc_ndomains);

	of_node_put(np);
	return 0;

err_free:
	for (i = 0; i < n; i++)
		ufc_free_domain(&domains[i]);
	kfree(domains);
	ufc_domains = NULL;
	of_node_put(np);
	return ret;
}
late_initcall_sync(exynos9610_ufc_init);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Exynos 9610/9611 user frequency control driver");
