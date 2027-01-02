# A trap's block that parks its fiber (a Fiber.yield inside it) leaves the
# next delivery of its signal to the fiber running then, as CRuby does: the
# two fibers get three runs of the block each, in turn.
$log = []; $cur = nil
trap("USR1") { $log << $cur; Fiber.yield if $cur }
def work(n) = n.times { |i| Process.kill(:USR1, $$) if i % 100 == 50 }
fs = { a: Fiber.new { work(300); :done }, b: Fiber.new { work(300); :done } }
until fs.empty?
  fs.keys.each { |k| $cur = k; fs.delete(k) if fs[k].resume == :done }
  $cur = nil
end
p $log
