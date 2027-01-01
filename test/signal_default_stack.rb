# Default SIGINT runs on the guarded normal stack, so reopened
# Interrupt#initialize and uncaught at_exit hooks handle normal recursion,
# rescue SystemStackError, and deliver trapped signals cleanly.
def sum_rec(n)
  return 0 if n == 0
  a = n + 1
  sum_rec(n - 1) + a
end

def deep(n) = deep(n + 1) + 1

$usr1 = 0
Signal.trap(:USR1) { $usr1 += 1 }

$main_pid = Process.pid

class Interrupt
  def initialize(msg = nil)
    Process.kill(:USR1, Process.pid)
    @sum = sum_rec(2000)
    @ov = if Process.pid == $main_pid
      begin
        deep(0)
      rescue SystemStackError
        :overflow_ok
      end
    else
      :child
    end
    super("INT")
  end
  attr_reader :sum, :ov
end

pid = Process.pid
go_r, go_w = IO.pipe
child = fork do
  go_w.close
  go_r.read(1)
  go_r.close
  Process.kill(:INT, pid)
  exit! 0
end
go_r.close
caught = begin
  go_w.write("x")
  go_w.close
  sleep 5
rescue Interrupt => e
  [:caught, e.sum, e.ov, $usr1 > 0]
ensure
  go_w.close unless go_w.closed?
end
Process.wait(child)
p caught

r, w = IO.pipe
sub = fork do
  r.close
  $stdout.reopen(w)
  $stderr.reopen("/dev/null", "w")
  w.close
  $usr1 = 0
  at_exit do
    s = sum_rec(2000)
    10.times do
      Process.kill(:USR1, Process.pid)
      sleep 0.001
    end
    puts "AT_EXIT:#{s}:#{$usr1 > 0}"
    $stdout.flush
  end
  spid = Process.pid
  k_r, k_w = IO.pipe
  killer = fork do
    k_w.close
    k_r.read(1)
    k_r.close
    Process.kill(:INT, spid)
    exit! 0
  end
  k_r.close
  k_w.write("x")
  k_w.close
  sleep 5
  Process.wait(killer)
end
w.close
out = r.read
r.close
Process.wait(sub)
p [out.strip, $?.termsig && Signal.signame($?.termsig)]
