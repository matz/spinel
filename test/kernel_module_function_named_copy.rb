# Kernel's module_function copy answers `Kernel.m` with Kernel's method,
# also when module_function names the method by a String, or runs in a
# later reopening of Kernel. (Instance calls of such a name keep Kernel's
# method, as before: the lookup cannot tell them from `Kernel.m`.)
class Object; def mf_str; :obj; end; def mf_late; :obj; end; end
module Kernel; def mf_str; :ker; end; module_function "mf_str"; end
module Kernel; def mf_late; :ker; end; end
module Kernel; module_function :mf_late; end
p Kernel.mf_str, Kernel.mf_late
