require_relative "iostate"
r, w = IO.pipe
p StreamState.closed?(w)
w.write("abc")
p StreamState.flush(w).equal?(w)
p r.read(3)
p StreamState.close(w)
p StreamState.closed?(w)
p StreamState.close(w)
begin
  StreamState.flush(w)
rescue IOError => e
  p e.message
end
r.close
p StreamState.closed?(r)
p StreamState.flush($stdout).equal?($stdout)
a, b = IO.pipe
a.freeze
begin
  StreamState.flush(a)
rescue FrozenError => e
  p e.class
end
p StreamState.close(a)
p StreamState.closed?(a)
b.close
class Flusher; def flush = :flushed; end
p StreamState.flush(Flusher.new)
# the flush writes out what a file still buffers
buffered = File.join(__dir__, "iostate.buf")
f = File.open(buffered, "w")
f.write("abc")
StreamState.flush(f)
p File.read(buffered)
f.close
File.delete(buffered)
# a write the limit refuses, so that the flush inside close fails
Signal.trap("XFSZ", "IGNORE")
limit = Process.getrlimit(:FSIZE)
path = File.join(__dir__, "iostate.tmp")
f = File.open(path, "w")
f.write("abc")
Process.setrlimit(:FSIZE, 0, limit[1])
begin
  StreamState.close(f)
  p :closed
rescue SystemCallError => e
  p e.class
ensure
  Process.setrlimit(:FSIZE, *limit)
end
p StreamState.closed?(f)
p StreamState.close(f)
File.delete(path)
# more pushed back than was read: the close cannot seek back, and raises nothing
File.write(path, "aaa")
%i[close flush].each do |operation|
  f = File.open(path)
  f.getc
  f.ungetc("zzzz")
  p StreamState.flush(f).equal?(f) if operation == :flush
  p StreamState.close(f)
  p StreamState.closed?(f)
end
File.delete(path)
# a close while another thread writes: one of the two gets the error of the refused output
Process.setrlimit(:FSIZE, 0, limit[1])
refused = Array.new(300) do
  f = File.open(path, "w")
  started = false
  writer = Thread.new do
    1000.times { f.write("a"); started = true }
    0
  rescue SystemCallError
    1
  rescue IOError
    0
  end
  Thread.pass until started
  closer = begin
    StreamState.close(f)
    0
  rescue SystemCallError
    1
  end
  writer.value + closer
end
Process.setrlimit(:FSIZE, *limit)
p refused.count(0)
File.delete(path)
# a flush drops what was read ahead and pushed back
File.write(path, "1\n2\n3\n")
f = File.open(path, "r+")
f.sync = true
f.read(2)
f.ungetc("zz")
StreamState.flush(f)
p f.gets
f.close
File.delete(path)
# a flush with no room for a handler leaves the extension's lock held
def deeper(io)
  StreamState.guarded_flush(io)
  begin
    deeper(io)
  rescue ArgumentError
    nil
  end
end
File.open(path, "w") do |io|
  deeper(io)
rescue SystemStackError => e
  p e.class
  p Thread.new { StreamState.flush(io).equal?(io) }.value
end
File.delete(path)
