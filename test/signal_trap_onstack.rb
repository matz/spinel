require "tmpdir"

# Trapped signals run on the alternate signal stack (SA_ONSTACK), so signals
# arriving near C stack exhaustion do not crash with SIGSEGV, and traps
# delivered during a blocking open run on the normal stack where recursion
# raises SystemStackError and nested traps preserve the alternate stack.
$hits = 0
Signal.trap(:USR1) { $hits += 1 }

def deep(n) = deep(n + 1) + 1

pid = Process.pid
stop_r, stop_w = IO.pipe
sender = fork do
  stop_w.close
  loop do
    break if IO.select([stop_r], nil, nil, 0.001)
    begin
      Process.kill(:USR1, pid)
    rescue Errno::ESRCH
      break
    end
  end
  stop_r.close
  exit! 0
end
stop_r.close
sleep 0.005 until $hits > 0
hits_before = $hits
caught = 0
while (caught < 20 || $hits == hits_before) && caught < 5000
  begin
    deep(0)
  rescue SystemStackError
    caught += 1
  end
end
hits_after = $hits
stop_w.write("x")
stop_w.close
Process.wait(sender)
hits_after_wait = $hits
Process.kill(:USR1, pid)
50.times { break if $hits > hits_after_wait; sleep 0.005 }
p [caught >= 20, hits_after > hits_before, $hits > hits_after_wait]

def run_fifo_trap(pid, fifo, &body)
  rpipe, wpipe = IO.pipe
  peer = fork do
    wpipe.close
    rpipe.read(1)
    rpipe.close
    sleep 0.05
    Process.kill(:USR2, pid)
    sleep 0.2
    begin
      File.open(fifo, File::WRONLY | File::NONBLOCK) { |f| f.puts "x" }
    rescue Errno::ENXIO
    end
    exit! 0
  end
  rpipe.close
  res = body.call(wpipe)
  Process.wait(peer)
  res
end

fifo = File.join(Dir.tmpdir, "spinel_onstack_fifo_#{pid}")
File.delete(fifo) if File.exist?(fifo)
File.mkfifo(fifo)

# 1. Raising from a trap during blocking FIFO open.
Signal.trap(:USR2) { raise "from trap" }
msg = run_fifo_trap(pid, fifo) do |wpipe|
  begin
    wpipe.write("g")
    wpipe.close
    File.read(fifo)
  rescue => e
    e.message
  end
end
p msg

# 2. Stack overflow inside a trap triggered during blocking FIFO open.
Signal.trap(:USR2) { deep(0) }
overflow_in_trap = run_fifo_trap(pid, fifo) do |wpipe|
  begin
    wpipe.write("g")
    wpipe.close
    File.read(fifo)
  rescue SystemStackError
    :trap_overflow_ok
  end
end
p overflow_in_trap

# 3. Nested trap: outer trap rescues an inner trap's raise, continues running
#    (including a rescued stack overflow), and exits cleanly.
outer_ov_done = false
Signal.trap(:USR1) { raise "inner" }
Signal.trap(:USR2) do
  begin
    Process.kill(:USR1, pid)
    sleep 0.005
  rescue => _e
  end
  ok = begin
    deep(0)
  rescue SystemStackError
    outer_ov_done = true
    :ok
  end
  raise "outer:#{ok}"
end
nested_ok = run_fifo_trap(pid, fifo) do |wpipe|
  begin
    wpipe.write("g")
    wpipe.close
    File.read(fifo)
    false
  rescue => e
    outer_ov_done && (e.message == "outer:ok" || e.message == "inner")
  end
end
File.delete(fifo)
p nested_ok

after = begin
  deep(0)
rescue SystemStackError
  :overflow_ok
end
p after
