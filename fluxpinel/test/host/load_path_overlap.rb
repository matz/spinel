# Two methods that write $LOAD_PATH in place overlap in two Fibers or Threads,
# and the kernel sees each change (a file of its own: an Enumerator made
# earlier would hide a missed one)
k = FxKernel::Paths.new
$LOAD_PATH.replace(%w[a b c])
other = Fiber.new { $LOAD_PATH.map! { |x| Fiber.yield if x == "a"; x } }
other.resume
n = 0
$LOAD_PATH.map! { |x| other.resume if (n += 1) == 2; p k.list; x + n.to_s }
p k.list

$LOAD_PATH.replace(%w[a b c])
started, go = Queue.new, Queue.new
other = Thread.new { $LOAD_PATH.delete_if { |x| (started << 1; go.pop) if x == "a"; false } }
started.pop
n = 0
$LOAD_PATH.map! { |x| (go << 1; other.join) if (n += 1) == 2; p k.list; x + n.to_s }
p k.list
