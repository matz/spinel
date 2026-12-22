# Method#arity of the builtin class methods
{
  File => %i[exist? readable_real? writable_real? executable_real?],
  Dir => %i[exist? glob open pwd mkdir chroot fchdir for_fd],
  Hash => %i[ruby2_keywords_hash ruby2_keywords_hash?], Time => %i[at],
  Process => %i[argv0 detach egid= euid= fork getpgid getpgrp gid= groups groups= initgroups maxgroups
                maxgroups= setpgid setpgrp setsid uid= waitall warmup],
  Kernel => %i[Float Integer at_exit autoload fork loop putc require require_relative syscall __dir__ __method__],
  GC => %i[stress= total_time measure_total_time measure_total_time=],
  Symbol => %i[all_symbols], Regexp => %i[timeout timeout=], Marshal => %i[load restore],
  Thread => %i[abort_on_exception= exit kill], Fiber => %i[[] []= blocking blocking? set_scheduler scheduler],
  Encoding => %i[aliases compatible? default_external default_external= find list name_list],
  Random => %i[bytes new_seed seed urandom], Class => %i[allocate], Module => %i[nesting used_modules],
}.each { |c, ms| p [c, ms.map { c.method(_1).arity }] }

class D < Dir; end
p D.method(:glob).arity
def Dir.glob(a, b, c) = 1
p Dir.method(:glob).arity
