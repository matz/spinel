# A trap runs while IO#fcntl waits for a lock (F_SETLKW), not after the wait:
# the process that holds the lock keeps it until the trap has run.
# (CRuby's wait ends with Errno::EINTR then, so it is started again.)
require 'tempfile'
MAC = RUBY_PLATFORM.include?('darwin')
SETLKW = MAC ? 9 : 7
LOCK = MAC ? [0, 0, 0, 3, 0].pack('q2ls2') : [1, 0, 0, 0, 0].pack('s2x4q2lx4')

file = Tempfile.new('lock')
locked, lock_out = IO.pipe
trapped, trap_out = IO.pipe
trap(:USR1) { trap_out.write 't' }
holder = fork do
  told = File.open(file.path, 'r+') do |f|
    f.fcntl(SETLKW, LOCK.dup)
    lock_out.write 'x'
    IO.select([trapped], nil, nil, 10)
  end
  exit!(told ? 0 : 1)
end
p locked.read(1)
me = $$
killer = fork do
  sleep 0.3
  Process.kill(:USR1, me)
  exit!(0)
end
File.open(file.path, 'r+') do |f|
  p f.fcntl(SETLKW, LOCK.dup)
rescue Errno::EINTR
  retry
end
Process.wait(killer)
p Process.wait2(holder)[1].exitstatus
