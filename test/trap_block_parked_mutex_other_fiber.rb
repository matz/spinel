# A trap's block parked on a fiber (a Fiber.yield inside it) leaves the other
# fibers out of trap context, as CRuby does: the main fiber takes a Mutex
# while it is parked. Inside a trap's block the lock still raises.
$m = Mutex.new
trap("USR1") { Fiber.yield }
def work(n) = n.times { |i| i }
f = Fiber.new { Process.kill(:USR1, $$); work(100_000); :done }
f.resume
begin
  $m.synchronize { puts "locked outside the parked block" }
rescue ThreadError => e
  puts "ThreadError: #{e.message}"
end
p f.resume
trap("USR2") do
  $m.lock
rescue ThreadError => e
  puts "in the block: #{e.message}"
end
Process.kill(:USR2, $$)
work(100_000)
