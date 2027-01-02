# A Thread started inside a trap's block runs outside trap context, as in
# CRuby: it takes a Mutex, where a Fiber made in the block could not.
def work(n) = n.times { |i| i }
def try = begin; Mutex.new.synchronize { :ok }; rescue ThreadError => e; e.message; end
trap("USR1") do
  $t = Thread.new { try }
  $f = Fiber.new { try }.resume
end
Process.kill(:USR1, $$)
work(100_000)
p $t.value
p $f
