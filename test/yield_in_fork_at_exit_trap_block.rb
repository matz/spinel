# A `yield` or `block_given?` in the block of fork, at_exit or a trap,
# inside a method, reaches the method's own block, as in a proc literal:
# the block runs later as a proc of its own (in the child, at the exit,
# in the handler), where the method's caller's block is not spliced in.
# So with Kernel as the receiver, and Kernel.trap is public as in CRuby.
$stdout.sync = true
def later(msg)
  pid = fork { puts msg; yield if block_given?; puts "after"; exit! 0 }
  Process.wait pid
end
later("a") { puts "in block" }
later("a2")
def pfork(n)
  pid = Process.fork { puts "got #{yield(n)}"; exit! 0 }
  Process.wait pid
  $?.exitstatus
end
p pfork(3) { |x| x * 7 }
def on_usr1(tag)
  Signal.trap("USR1") { puts "#{tag} #{block_given? ? yield(tag) : 'no block'}" }
  Process.kill("USR1", Process.pid)
  sleep 0.05
end
on_usr1("t1") { |t| t.upcase }
on_usr1("t2")
def on_usr2
  trap("USR2") { yield :usr2 }
  Process.kill("USR2", Process.pid)
  sleep 0.05
end
on_usr2 { |s| puts "bare trap #{s}" }
def at_end(n)
  at_exit { puts "at_exit #{n} #{block_given? ? yield(n) : '-'}" }
end
at_end(1) { |k| k + 100 }
at_end(2)
def each_twice
  [1, 2].each { |i| yield i }
end
each_twice { |i| puts "each #{i}" }
def kfork(n)
  pid = Kernel.fork { puts "kernel fork #{block_given? ? yield(n) : '-'}"; exit! 0 }
  Process.wait pid
end
kfork(2) { |x| x * 3 }
kfork(4)
def kexit = Kernel.at_exit { puts "kernel at_exit #{yield}" }
kexit { :bye }
def ktrap
  Kernel.trap("USR1") { puts "kernel trap #{yield}" }
  Process.kill("USR1", Process.pid)
  sleep 0.05
end
ktrap { :sig }
puts "main end"
