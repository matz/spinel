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
# A fiber made inside a trap's block is in trap context, for good, and so
# are the fibers it makes; one made outside and resumed inside is not.
def try = begin; Mutex.new.synchronize { :ok }; rescue ThreadError => e; e.message; end
outside = Fiber.new { try }
trap("USR1") do
  $late = Fiber.new { Fiber.yield try; try }
  $r = [$late.resume, outside.resume, Fiber.new { Fiber.new { try }.resume }.resume]
end
Process.kill(:USR1, $$)
work(100_000)
p $r
p $late.resume
