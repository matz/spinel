# Process.detach itself: the waiter is a Thread.
pid = spawn("true")
p Process.detach(pid).value.success?
