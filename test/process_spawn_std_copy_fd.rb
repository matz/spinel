# The copy of stdout for `out: 1` does not take the lowest free descriptor n, which `9 => n` and `err: n` name as a source.
r, w = IO.pipe
n = r.fileno
r.close
w.close
dst = n == 9 ? 8 : 9

def spawn_status(fd, **opts)
  pid = Process.spawn("sh", "-c", "echo x >&#{fd}", **opts)
  Process.wait(pid)
  "spawned #{$?.exitstatus}"
rescue SystemCallError => e
  e.class.to_s
end

puts spawn_status(dst, dst => n)
puts spawn_status(dst, out: 1, dst => n)
puts spawn_status(2, err: n, out: 1)
