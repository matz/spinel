# A test of both markers whose branch does not leave the method guards
# nothing: the value stays boxed, and --warn-widen still names the return
# of send_some.
class Sub
  def initialize(io)
    @io = io
  end

  def send_some(bytes)
    written = @io.write_nonblock(bytes, exception: false)
    if written == :wait_writable || written == :wait_readable
      puts "would block"
    end

    count = 0
    count += written
    count
  end
end

r, w = IO.pipe
p Sub.new(w).send_some("hi")
r.close
w.close
