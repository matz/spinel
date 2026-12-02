# A program that writes RbConfig::CONFIG through a target of a multiple
# assignment has a CONFIG of its own making: a `case` on it runs.
require "rbconfig"

RbConfig::CONFIG["host_os"], _rest = "mingw32", 1
case RbConfig::CONFIG["host_os"]
when /mswin|mingw/ then p :windows
else p :unix
end
