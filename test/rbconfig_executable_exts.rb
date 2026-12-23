# RbConfig::CONFIG has EXECUTABLE_EXTS, the suffixes of an executable, which
# a search of PATH splits, and RUBY_INSTALL_NAME.
cfg = RbConfig::CONFIG
p cfg["EXECUTABLE_EXTS"]
p cfg["EXECUTABLE_EXTS"].split | [cfg["EXEEXT"]]
p cfg["RUBY_INSTALL_NAME"] == cfg["ruby_install_name"]
