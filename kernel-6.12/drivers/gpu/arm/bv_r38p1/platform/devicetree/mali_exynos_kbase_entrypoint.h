/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
#ifndef _MALI_EXYNOS_KBASE_ENTRYPOINT_H_
#define _MALI_EXYNOS_KBASE_ENTRYPOINT_H_

struct kbase_device;
struct kbase_context;
struct kbase_jd_atom;

static inline void mali_exynos_set_count(struct kbase_jd_atom *katom,
					 int state, bool add)
{
}

static inline void mali_exynos_sum_jobs_time(int slot)
{
}

static inline void mali_exynos_update_job_load(struct kbase_jd_atom *katom,
					       ktime_t *end_timestamp)
{
}

static inline void mali_exynos_update_jobslot_util(int slot, bool active,
						   u32 util)
{
}

static inline void mali_exynos_set_jobslot_status(int slot, bool active)
{
}

static inline void mali_exynos_coherency_set_coherency_feature(void)
{
}

static inline void mali_exynos_llc_set_awuser(void)
{
}

static inline void mali_exynos_llc_set_aruser(void)
{
}

static inline int mali_exynos_legacy_jm_enter_protected_mode(
	struct kbase_device *kbdev)
{
	return 0;
}

static inline int mali_exynos_legacy_jm_exit_protected_mode(
	struct kbase_device *kbdev)
{
	return 0;
}

static inline void mali_exynos_legacy_pm_exit_protected_mode(
	struct kbase_device *kbdev)
{
}

static inline void mali_exynos_update_lastjob_time(int slot)
{
}

static inline void mali_exynos_update_jobsubmit_time(void)
{
}

static inline void mali_exynos_update_firstjob_time(void)
{
}

static inline void mali_exynos_amigo_interframe_hw_update(void)
{
}

static inline void mali_exynos_amigo_interframe_hw_update_eof(void)
{
}

static inline int mali_exynos_ioctl(struct kbase_context *kctx,
				    unsigned int cmd, unsigned long arg)
{
	return -ENOTTY;
}

static inline void mali_exynos_set_thread_priority(struct kbase_context *kctx)
{
}

static inline void mali_exynos_set_thread_affinity(void)
{
}

static inline bool mali_exynos_dmabuf_is_cached(struct dma_buf *dmabuf)
{
	return false;
}

static inline void mali_exynos_coherency_reg_map(void)
{
}

static inline void mali_exynos_coherency_reg_unmap(void)
{
}

static inline void mali_exynos_set_pm_state_resume_begin(void)
{
}

static inline void mali_exynos_set_pm_state_resume_end(void)
{
}

#endif
