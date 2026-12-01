# A program that writes RbConfig::CONFIG through `&&=` (or `||=`) has a
# CONFIG of its own making: a `case` on it runs.
require "rbconfig"

RbConfig::CONFIG["host_os"] &&= "mingw32"
case RbConfig::CONFIG["host_os"]
when /mswin|mingw/ then p :windows
else p :unix
end
