# A Signal.trap proc runs while the main thread computes, a thread alive or
# not: once a thread exists the runtime runs the procs on a thread of its own,
# which under Fluxpinel's one worker gets its turn only when main waits, so the
# signal is flagged for main's next poll as well (spinel #12759, #12761).
$got = nil
trap('INT') { $got = true }
t0 = Time.now
Process.spawn('sh', '-c', "sleep 0.2; kill -INT #{Process.pid}")
x = 0
x += 1 while $got.nil? && Time.now - t0 < 3
p $got ? Time.now - t0 < 2 : :never
Process.wait

Thread.new { sleep 5 }
$got = nil
t0 = Time.now
Process.spawn('sh', '-c', "sleep 0.2; kill -INT #{Process.pid}")
x += 1 while $got.nil? && Time.now - t0 < 3
p $got ? Time.now - t0 < 2 : :never
Process.wait

# a proc that raises reaches main in its loop, and a sibling at Thread.pass
# does not take the signal
trap('INT') { raise Interrupt }
sibling = Thread.new { loop { Thread.pass } }
t0 = Time.now
Process.spawn('sh', '-c', "sleep 0.2; kill -INT #{Process.pid}")
begin
  x += 1 while Time.now - t0 < 3
  p :ran_to_the_end
rescue Interrupt
  p Time.now - t0 < 2
end
p sibling.alive?
sibling.kill
Process.wait
