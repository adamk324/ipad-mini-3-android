#!/usr/bin/env python3
"""Our small changes to Orchard's Linux, for Android. Usage: patch.py LINUX"""
import pathlib, sys

top = pathlib.Path(sys.argv[1])


def change(path, old, new):
    f = top / path
    s = f.read_text(encoding="utf8")
    assert s.count(old) == 1, (path, old, s.count(old))
    f.write_text(s.replace(old, new), encoding="utf8")


# The A7's display pipe. Android's pictures always have an alpha channel; with one opaque layer
# it means nothing, and the bytes are the same.
change("drivers/gpu/drm/adbe/adbe_h4.c", "static const u32 h4_formats[] = {\n\tDRM_FORMAT_XRGB8888,\n", "static const u32 h4_formats[] = {\n\tDRM_FORMAT_XRGB8888,\n\tDRM_FORMAT_ARGB8888,\n")

# asp.readonly=1: a start that cannot write to the iPad's own storage, whatever asks for it. The
# driver then sends neither writes nor unmaps, and not even the unlock before them.
A = "drivers/block/asp.c"
change(A, "static bool asp_cmd_allowed(const struct asp_cmd_hdr *cmd)\n{\n\tswitch (cmd->op) {\n",
       "static bool asp_readonly;\nmodule_param_named(readonly, asp_readonly, bool, 0444);\n"
       "MODULE_PARM_DESC(readonly, \"never send a command that writes\");\n\n"
       "static bool asp_cmd_allowed(const struct asp_cmd_hdr *cmd)\n{\n\tswitch (cmd->op) {\n"
       "\tcase ASP_CMD_WRITE_USERAREA:\n\tcase ASP_CMD_UNMAP:\n\tcase ASP_CMD_WRITE_UNLOCK:\n\t\treturn !asp_readonly;\n")
change(A, "\tcase ASP_CMD_READ_USERAREA:\n\tcase ASP_CMD_WRITE_USERAREA:\n\tcase ASP_CMD_UNMAP:\n\tcase ASP_CMD_FLUSH:\n\tcase ASP_CMD_WRITE_UNLOCK:\n", "\tcase ASP_CMD_READ_USERAREA:\n\tcase ASP_CMD_FLUSH:\n")
change(A, "\tstatus = asp_submit_sync_admin_cmd(asp->admin_rq, cmd, NULL, 0);\n\tif (status) {\n\t\tdev_err(asp->dev, \"could not enable writes: %d\", status);\n",
       "\tif (asp_readonly)\n\t\tdev_info(asp->dev, \"read only: no command that writes will be sent\\n\");\n"
       "\tstatus = asp_readonly ? 0 : asp_submit_sync_admin_cmd(asp->admin_rq, cmd, NULL, 0);\n\tif (status) {\n\t\tdev_err(asp->dev, \"could not enable writes: %d\", status);\n")

# A plane with alpha has to say how it blends
H = "drivers/gpu/drm/adbe/adbe_h4.c"
change(H, "#include <drm/drm_atomic_helper.h>\n", "#include <drm/drm_atomic_helper.h>\n#include <drm/drm_blend.h>\n")
change(H, "\tdrm_plane_helper_add(&h4->plane, &h4_plane_helper_funcs);\n",
       "\tdrm_plane_helper_add(&h4->plane, &h4_plane_helper_funcs);\n"
       "\tret = drm_plane_create_blend_mode_property(&h4->plane, BIT(DRM_MODE_BLEND_PIXEL_NONE) |\n"
       "\t\t\t\t\t\t   BIT(DRM_MODE_BLEND_PREMULTI) |\n\t\t\t\t\t\t   BIT(DRM_MODE_BLEND_COVERAGE));\n\tif (ret)\n\t\treturn ret;\n")

# The A7 has no CRC32 instructions. Orchard's kernel carries them out for 64-bit programs; Android's
# 32-bit memory manager uses them without asking, so 32-bit programs (T32 and A32) need it as well.
T = "arch/arm64/kernel/traps.c"
change(T, "static bool try_emulate_crc32(struct pt_regs *regs, u32 insn)\n{\n", """static bool try_emulate_compat_crc32(struct pt_regs *regs, u32 insn)
{
	unsigned int sz, rd, rn, rm = insn & 0xf;
	bool castagnoli;
	__le32 data;
	u32 acc;

	if (compat_thumb_mode(regs)) {
		if ((insn & 0xffe0f0c0) != 0xfac0f080)
			return false;
		castagnoli = insn & BIT(20);
		rn = (insn >> 16) & 0xf;
		rd = (insn >> 8) & 0xf;
		sz = (insn >> 4) & 3;
	} else {
		if ((insn & 0xff900df0) != 0xe1000040)
			return false;
		castagnoli = insn & BIT(9);
		rn = (insn >> 16) & 0xf;
		rd = (insn >> 12) & 0xf;
		sz = (insn >> 21) & 3;
	}
	if (sz == 3 || rd == 15 || rn == 15 || rm == 15)
		return false;

	acc = pt_regs_read_reg(regs, rn);
	data = cpu_to_le32(pt_regs_read_reg(regs, rm));
	acc = castagnoli ? crc32c(acc, &data, 1 << sz) :
			   crc32_le(acc, &data, 1 << sz);
	pt_regs_write_reg(regs, rd, acc);

	arm64_skip_faulting_instruction(regs, 4);
	return true;
}

static bool try_emulate_crc32(struct pt_regs *regs, u32 insn)
{
""")
change(T, "	    cpu_have_named_feature(CRC32) || compat_user_mode(regs))\n		return false;\n",
       "	    cpu_have_named_feature(CRC32))\n		return false;\n	if (compat_user_mode(regs))\n		return try_emulate_compat_crc32(regs, insn);\n")

# Android 12's memory watcher (lmkd) waits for the apps it closes through a pidfd. It takes a
# hang-up on any of its files for its lost connection to the system server, cuts that, and then
# loops for ever. Newer kernels add the hang-up when the process has been reaped; older ones did not.
change("fs/pidfs.c", "\t\tpoll_flags = EPOLLIN | EPOLLRDNORM | EPOLLHUP;\n", "\t\tpoll_flags = EPOLLIN | EPOLLRDNORM;\n")

# Android 12's libbinder does not know this answer to a one-way call to a frozen app: it throws
# "Unknown error", which brings the system server down. The call is queued, so it is complete.
change("drivers/android/binder/error.rs", "    pub(crate) fn new_frozen_oneway() -> Self {\n        Self {\n            reply: BR_TRANSACTION_PENDING_FROZEN,\n",
       "    pub(crate) fn new_frozen_oneway() -> Self {\n        Self {\n            reply: BR_TRANSACTION_COMPLETE,\n")

# The iPad mini's panel has 326 dots per inch, not 96: 120 x 160 mm, 7.9 inches
change("drivers/gpu/drm/adbe/adbe_h4.c", "DRM_MODE_RES_MM(width, 96ul)", "DRM_MODE_RES_MM(width, 326ul)")
change("drivers/gpu/drm/adbe/adbe_h4.c", "DRM_MODE_RES_MM(height, 96ul)", "DRM_MODE_RES_MM(height, 326ul)")

# The processor by its name in /proc/cpuinfo, where apps look for it (as Android's own kernels do)
C = "arch/arm64/kernel/cpuinfo.c"
change(C, "\t\t\t   MIDR_REVISION(midr), COMPAT_ELF_PLATFORM);\n", "\t\t\t   MIDR_REVISION(midr), COMPAT_ELF_PLATFORM);\n\telse\n\t\tseq_puts(m, \"model name\\t: Apple A7 (Cyclone)\\n\");\n")
change(C, "\tseq_printf(m, \"CPU revision\\t: %d\\n\\n\", MIDR_REVISION(midr));\n", "\tseq_printf(m, \"CPU revision\\t: %d\\n\\n\", MIDR_REVISION(midr));\n\tif (cpu == cpumask_last(cpu_online_mask))\n\t\tseq_puts(m, \"Hardware\\t: Apple A7 (S5L8960X)\\n\");\n")

# Android's pictures (icons too) are dumb buffers of the display that only the GPU writes to. Between
# two uses nobody holds their pages, and nothing tells the kernel that they were written: when memory
# is short it drops them as clean, and they come back empty. So a buffer holds its pages from the
# start, as one that has been shown does anyway. This also writes the zeroes of the new pages out of
# the CPU's caches, before the GPU draws.
change(H, "static int h4_dumb_create(", """static int h4_dumb_keep(struct drm_file *file, u32 handle)
{
	struct drm_gem_object *obj = drm_gem_object_lookup(file, handle);
	struct sg_table *sgt;

	if (!obj)
		return -ENOENT;
	sgt = drm_gem_shmem_get_pages_sgt(to_drm_gem_shmem_obj(obj));
	drm_gem_object_put(obj);

	return PTR_ERR_OR_ZERO(sgt);
}

static int h4_dumb_create(""")
change(H, "\treturn drm_gem_shmem_create_with_handle(file, drm, args->size, &args->handle);\n", """	ret = drm_gem_shmem_create_with_handle(file, drm, args->size, &args->handle);
	if (ret)
		return ret;
	ret = h4_dumb_keep(file, args->handle);
	if (ret)
		drm_gem_handle_delete(file, args->handle);

	return ret;
""")

# The backlight's lowest steps cannot be told from "off". A screen that is on has to stay readable, or
# nobody finds the slider again: 1..2047 becomes 500..2047, and 0 stays off.
B = "drivers/video/backlight/apple-pmu-wled.c"
change(B, "#define WLED_MAX\t2047\n", "#define WLED_MAX\t2047\n#define WLED_FLOOR\t500\n")
change(B, "\t\treturn regmap_write(w->map, w->enable, 0);\n", "\t\treturn regmap_write(w->map, w->enable, 0);\n\tlevel = WLED_FLOOR + level * (WLED_MAX - WLED_FLOOR) / WLED_MAX;\n")

# Android 12's wificond looks for the station's data without the "nested" flag that newer kernels set on
# it, finds nothing, and shows an empty Wi-Fi icon. It also wants to know the packets sent and failed.
N = "net/wireless/nl80211.c"
change(N, "\tlink_sinfoattr = nla_nest_start(msg, NL80211_ATTR_STA_INFO);\n", "\tlink_sinfoattr = nla_nest_start_noflag(msg, NL80211_ATTR_STA_INFO);\n")
change(N, "\tsinfoattr = nla_nest_start(msg, NL80211_ATTR_STA_INFO);\n", "\tsinfoattr = nla_nest_start_noflag(msg, NL80211_ATTR_STA_INFO);\n")
change("drivers/net/wireless/broadcom/brcm80211/brcmfmac/cfg80211.c", "\t\tsinfo->txrate.legacy = le32_to_cpu(rate) * 5;\n\t}\n\treturn 0;\n",
       "\t\tsinfo->txrate.legacy = le32_to_cpu(rate) * 5;\n\t}\n\tsinfo->filled |= BIT_ULL(NL80211_STA_INFO_TX_PACKETS) | BIT_ULL(NL80211_STA_INFO_TX_FAILED);\n"
       "\tsinfo->tx_packets = ifp->ndev->stats.tx_packets;\n\tsinfo->tx_failed = ifp->ndev->stats.tx_errors;\n\treturn 0;\n")
