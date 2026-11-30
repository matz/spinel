# STDERR.syswrite past a pipe's room raises IO::TimeoutError under
# STDERR.timeout after STDERR (sync) is reopened onto an IO.pipe write
# end whose sync is false.
r, w = IO.pipe
w.sync = false
STDERR.sync = true
save = STDERR.dup
STDERR.reopen(w)
STDERR.timeout = 0.2
t = Thread.new do
  loop { STDERR.syswrite("y" * 65536) }
rescue IO::TimeoutError
  :timeout
end
res = t.join(5) ? t.value : :hung
STDERR.reopen(save)
p res
p STDERR.sync
exit!(0)
