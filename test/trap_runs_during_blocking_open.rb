require "tmpdir"

# A trap proc runs while an open(2) of a FIFO waits for the other end, as
# CRuby's does, and the open goes on after it. A raise in the proc leaves
# the open.
$stdout.sync = true
me = Process.pid
fifo = File.join(Dir.tmpdir, "spinel_trap_open_fifo_#{me}")
File.mkfifo(fifo)
trap(:USR1) { puts "trap ran" }

def peer(me, fifo, mode, sig)
  fork do
    sleep 0.2
    Process.kill(sig, me)
    sleep 0.3
    begin
      if mode == "w"
        File.open(fifo, File::WRONLY | File::NONBLOCK) { |f| f.puts "data" }
      else
        File.open(fifo, "r") { |f| f.read }
      end
    rescue Errno::ENXIO
    end
    exit! 0
  end
end

[:read, :readlines, :open_read, :open_write].each do |m|
  pid = peer(me, fifo, m == :open_write ? "r" : "w", :USR1)
  r = case m
      when :read then File.read(fifo)
      when :readlines then File.readlines(fifo)
      when :open_read then File.open(fifo) { |f| f.gets }
      when :open_write then File.open(fifo, "w") { |f| f.puts "out" }; :written
      end
  p [m, r]
  Process.wait pid
end

trap(:USR2) { raise "from trap" }
pid = peer(me, fifo, "w", :USR2)
begin
  File.read(fifo)
rescue => e
  p [e.class, e.message]
end
Process.wait pid
trap(:USR2, "DEFAULT")

pid = peer(me, fifo, "w", :USR1)
p File.read(fifo)
Process.wait pid
File.delete(fifo)
