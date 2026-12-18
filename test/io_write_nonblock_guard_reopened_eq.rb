# A reopened Symbol#== can answer false for a marker, which then gets past
# the guard: the local stays boxed, and --warn-widen still names the return
# of send_some (the Makefile's infer-test checks that).
class Symbol
  def ==(other)
    false
  end
end

class Sub
  def initialize(io)
    @io = io
  end

  def send_some(bytes)
    written = @io.write_nonblock(bytes, exception: false)
    return 0 if written == :wait_writable || written == :wait_readable

    count = 0
    count += written
    count
  end
end

r, w = IO.pipe
sub = Sub.new(w)
p sub.send_some("hi")
r.close
w.close

# a full pipe answers the marker, which the reopened == does not recognize
r2, w2 = IO.pipe
full = Sub.new(w2)
chunk = "x" * 65536
begin
  100.times { full.send_some(chunk) }
rescue TypeError => e
  puts e.class
end
