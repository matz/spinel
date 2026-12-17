# A guard on :wait_writable alone leaves :wait_readable possible: the value
# stays boxed, and --warn-widen still names the return of send_some.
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
