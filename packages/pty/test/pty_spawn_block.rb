# PTY.spawn with a block: the block is given the reader, the writer and the
# pid, the call answers nil, and the descriptors stay open
require "pty"
require "io/console"

r = PTY.spawn("read x; echo got $x; exit 3") do |reader, writer, pid|
  reader.winsize = [10, 20]
  p reader.winsize, writer.sync, pid.class
  writer.puts "hi"
  line = reader.gets
  line = reader.gets unless line.include?("got")
  p line
  Process.wait(pid)
  9
end
p r, $?.exitstatus

held = nil
begin
  PTY.spawn("cat") do |reader, writer, pid|
    held = [reader, writer]
    raise "out"
  end
rescue RuntimeError => e
  p e.message, held.map(&:closed?)
end
held.each(&:close)

p(PTY.spawn("true") { |_r, _w, pid| break pid.class })

class Term
  def run(cmd)
    PTY.spawn(cmd) do |reader, writer, pid|
      @reader = reader
      @pid = pid
      @out = @reader.gets
      Process.wait(@pid)
    end
    @out
  end
end
p Term.new.run("echo term")

# through a constant alias, and in parentheses
P = PTY
p P.spawn("true") { |_r, _w, pid| Process.wait(pid) }
p((PTY).spawn("true") { |_r, _w, pid| Process.wait(pid) })

# the form without one keeps its Array
reader, _writer, pid = PTY.spawn("echo plain")
p reader.gets, reader.close_on_exec?
Process.wait(pid)
