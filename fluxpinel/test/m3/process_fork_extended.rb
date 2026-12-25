# the _fork of a module that extends Process comes after that of Process
$stdout.sync = true
Process.extend(Module.new { def _fork = (puts "extended"; super) })
Process.wait(fork { puts "child" })
pid = fork { puts "again" }
Process.wait(pid)
p $?.success?
