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
