# readpartial / sysread with a buffer held in a value of more than one type,
# on a receiver that may also be a program class that owns the name
class Reader
  def initialize(io, buf)
    @io = io
    @chunk = [1, 2] if ARGV.size > 99
    @chunk = buf
  end

  def take(n)
    r = @io.readpartial(n, @chunk)
    [r.equal?(@chunk), @chunk]
  end

  def take_sys(n)
    @io.sysread(n, @chunk)
    @chunk
  end
end

class Stream
  def readpartial(n, buf) = nil
  def sysread(n, buf) = nil
end

Reader.new(Stream.new, String.new(capacity: 16)).take(3)
Reader.new(Stream.new, String.new(capacity: 16)).take_sys(3)
r, w = IO.pipe
w.write("xyzuvw")
p Reader.new(r, String.new(capacity: 16)).take(3)
p Reader.new(r, +"old").take_sys(3)
w.close
begin
  Reader.new(r, +"").take(3)
rescue EOFError => e
  puts "EOFError: #{e.message}"
end
