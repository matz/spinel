# After `w = io.write_nonblock(s, exception: false)` and an early exit on
# both :wait_writable and :wait_readable, w is an Integer: send_some returns
# an Integer and --warn-widen names no slot (the Makefile's infer-test
# compiles this with --warn-widen).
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

  def send_two_guards(bytes)
    written = @io.write_nonblock(bytes, exception: false)
    return -1 if written == :wait_readable
    return -2 if :wait_writable == written
    written + 1
  end
end

r, w = IO.pipe
sub = Sub.new(w)
p sub.send_some("hi")
p sub.send_two_guards("abc")
p sub.send_some("hi").class
r.close
w.close

# a full pipe answers the marker: the guard leaves with its value
r2, w2 = IO.pipe
full = Sub.new(w2)
chunk = "x" * 65536
n = 0
n += 1 while full.send_some(chunk) > 0
p n > 0
p full.send_some(chunk)
p full.send_two_guards(chunk)
