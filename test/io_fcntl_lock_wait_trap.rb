# A trap runs while IO#fcntl waits for a lock (F_SETLKW), not after the wait.
# (CRuby's wait ends with Errno::EINTR then, so it is started again.)
require 'tempfile'
MAC = RUBY_PLATFORM.include?('darwin')
SETLKW = MAC ? 9 : 7
LOCK = MAC ? [0, 0, 0, 3, 0].pack('q2ls2') : [1, 0, 0, 0, 0].pack('s2x4q2lx4')

def now = Process.clock_gettime(Process::CLOCK_MONOTONIC)

$trapped = nil
trap(:USR1) { $trapped = now }
file = Tempfile.new('lock')
r, w = IO.pipe
holder = fork do
  File.open(file.path, 'r+') do |f|
    f.fcntl(SETLKW, LOCK.dup)
    w.write 'x'
    sleep 2
  end
end
w.close
p r.read(1)
me = $$
killer = fork { sleep 0.3; Process.kill(:USR1, me) }
File.open(file.path, 'r+') do |f|
  begin
    p f.fcntl(SETLKW, LOCK.dup)
  rescue Errno::EINTR
    retry
  end
  p now - $trapped > 0.8
end
Process.wait(killer)
Process.wait(holder)
