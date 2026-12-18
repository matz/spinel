# IO#write_nonblock answers an Integer or :wait_writable, so a guard on
# :wait_writable alone narrows the value, and --warn-widen names nothing.
class Sub
  def initialize(io)
    @io = io
  end

  def send_some(bytes)
    written = @io.write_nonblock(bytes, exception: false)
    return 0 if written == :wait_writable

    count = 0
    count += written
    count
  end
end

r, w = IO.pipe
p Sub.new(w).send_some("hi")
r.close
w.close
