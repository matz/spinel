# A `loop` whose value is read polls as one written as a statement does:
# the program ends while a thread still computes in it, and a trap runs.
started = Queue.new
Thread.new { started << 1; n = 0; x = loop { n += 1; break n if n < 0 }; p x }
started.pop

hit = false
trap(:USR1) { hit = true }
Process.kill(:USR1, Process.pid)
got = loop { break 5 if hit }
p got
puts "main done"
