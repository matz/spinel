# The same for an instance method of a class that is not an IO.
class Sink
  def write_nonblock(bytes, exception: true) = bytes.empty? ? 1 : :other
end

class Sub
  def initialize(sink)
    @sink = sink
  end

  def send_some(bytes)
    written = @sink.write_nonblock(bytes, exception: false)
    return 0 if written == :wait_writable || written == :wait_readable

    count = 0
    count += written
    count
  end
end

sub = Sub.new(Sink.new)
p sub.send_some("")
begin
  sub.send_some("x")
rescue TypeError => e
  puts e.message
end
