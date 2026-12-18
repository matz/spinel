# A local the method writes twice is not narrowed: the second call's value
# is not the one the guard tested, and --warn-widen still names the return.
class Sub
  def initialize(io)
    @io = io
  end

  def send_some(bytes)
    written = @io.write_nonblock(bytes, exception: false)
    return 0 if written == :wait_writable || written == :wait_readable

    written = @io.write_nonblock(bytes, exception: false)
    count = 0
    count += written
    count
  end
end

r, w = IO.pipe
p Sub.new(w).send_some("hi")
r.close
w.close
