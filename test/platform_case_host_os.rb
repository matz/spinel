# A `case` on the build configuration's host OS, as a library picks its
# terminal or process layer: the branch for another OS never runs on the
# machine the program is compiled for, so what it holds is not compiled, nor
# is its require loaded, as a RUBY_PLATFORM guard's branch is not. A regexp
# of plain alternatives against the platform or the OS name is read the
# same way, as `=~`, `!~` or `match?`, and as a `when`.
require "rbconfig"

case RbConfig::CONFIG["host_os"]
when /mswin|mingw|bccwin|wince|emc/
  require "no_such_console_library"
  eval("Windows = 1")
  win_api = 1
  os = :windows
when "beos", /AMIGA/i
  eval("1")
  os = :exotic
else
  os = :unix
end
p os, win_api

if RUBY_PLATFORM =~ /mswin|mingw/
  eval("1")
end
p(RUBY_PLATFORM =~ /mswin|mingw/)
p RUBY_PLATFORM !~ /mswin|mingw/, RUBY_PLATFORM.match?(/mswin/)
p(/MINGW/i =~ RbConfig::CONFIG["host_os"])
p((RbConfig::CONFIG["target_os"] =~ /darwin|linux/).is_a?(Integer))
p(RbConfig::CONFIG["host_os"] =~ /darwin|linux/ ? :known : :other)
