# fork calls Process._fork, which the program can override
$stdout.sync = true
module Hook
  def _fork = (pid = super; puts "hook child" if pid == 0; pid)
end
p Process.respond_to?(:_fork), Process.method(:_fork).owner
Process.singleton_class.prepend(Hook)
def wait(pid) = Process.wait(pid)
wait(fork { puts "a" })
wait(Process.fork { puts "b" })
wait(Kernel.fork { puts "c" })
pid = fork; (puts "d"; exit!(0)) unless pid; wait(pid)
pid = Process.fork; (puts "e"; exit!(0)) unless pid; wait(pid)
pid = Process._fork; (puts "g"; exit!(0)) if pid == 0; wait(pid)
wait(Object.new.instance_eval { fork { puts "h" } })
`true`; system("true"); wait(spawn("true"))
module Bad; def _fork = -7; end
Process.singleton_class.prepend(Bad); p fork { puts "no" }
module Bad2; def _fork = "x"; end
Process.singleton_class.prepend(Bad2); p (fork rescue [$!.class, $!.message])
