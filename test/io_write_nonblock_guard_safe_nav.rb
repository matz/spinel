# `io&.write_nonblock(...)` answers nil when io is nil, and nil passes both
# marker tests: the local stays boxed, and --warn-widen still names the
# return of send_some (the Makefile's infer-test checks that).
class Sub
  def initialize(io)
    @io = io
  end

  def send_some(bytes)
    written = @io&.write_nonblock(bytes, exception: false)
    return 0 if written == :wait_writable || written == :wait_readable

    count = 0
    count += written
    count
  end
end

r, w = IO.pipe
p Sub.new(w).send_some("hi")
begin
  Sub.new(nil).send_some("hi")
rescue TypeError => e
  puts e.message
end
r.close
w.close
