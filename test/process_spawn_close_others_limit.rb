# Lowering the soft limit leaves higher descriptors open.
pipes = Array.new(16) { IO.pipe }
r, w = pipes.pop
pipes.each { |pair| pair.each(&:close) }
w.close_on_exec = false
_, hard = Process.getrlimit(:NOFILE)
Process.setrlimit(:NOFILE, 24, hard)
Process.wait(spawn("sh", "-c", "echo redirected >&3", 3 => w, close_others: true))
p $?.exitstatus

check = 'if test -e /dev/fd/$1; then echo inherited; else echo closed; fi'
Process.wait(spawn("sh", "-c", check, "sh", w.fileno.to_s, close_others: true))
exec("sh", "-c", check, "sh", w.fileno.to_s, close_others: true)
