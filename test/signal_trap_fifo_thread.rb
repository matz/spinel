require "tmpdir"

# A trap proc triggered during a blocking FIFO open may spawn a Thread that
# allocates and writes to the FIFO; sp_fifo_open_read switches to the
# multi-threaded wait path so the spawned thread can run and trigger GC.
pid = Process.pid
fifo = File.join(Dir.tmpdir, "spinel_trap_fifo_thr_#{pid}")
File.delete(fifo) if File.exist?(fifo)
File.mkfifo(fifo)

$t = nil
Signal.trap(:USR1) do
  $t = Thread.new do
    sleep 0.05
    arr = Array.new(20_000) { |i| "s#{i}" }
    File.open(fifo, "w") { |f| f.write("ok:#{arr.size}") }
  end
end

rpipe, wpipe = IO.pipe
killer = fork do
  wpipe.close
  rpipe.read(1)
  rpipe.close
  sleep 0.05
  Process.kill(:USR1, pid)
  exit! 0
end
rpipe.close

wpipe.write("g")
wpipe.close
data = File.read(fifo)
$t&.join
Process.wait(killer)
File.delete(fifo)
puts data
