# An ivar typed as an IO that can be nil, called with `&.`: a nil io answers
# nil, which is no Integer, so the guard narrows nothing and `w + 1` raises
# NoMethodError as it does without the guard.
class W
  def initialize = @io = nil

  def attach(io) = @io = io

  def go(bytes)
    w = @io&.write_nonblock(bytes, exception: false)
    return 0 if w == :wait_writable

    w + 1
  end
end

r, wp = IO.pipe
x = W.new
x.attach(wp)
p x.go("a")
begin
  W.new.go("a")
rescue NoMethodError => e
  p e.class
end
r.close
wp.close
