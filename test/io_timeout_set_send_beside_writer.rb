# x.public_send(:timeout=, v) where x can be an IO, a class with an attribute
# of the name or a class with a method of its own: the IO has one arm, and
# answers itself as IO#timeout= does.
class Attr
  attr_accessor :timeout
end

class Own
  attr_reader :timeout
  def timeout=(v)
    @timeout = v * 2
  end
end

def set(x, v) = x.public_send(:timeout=, v)
def set_named(x, v) = x.public_send("timeout#{"=" if v}", v)
def set_list(x, *v) = x.public_send(:timeout=, *v)
def assign(x, v) = x.timeout = v

r, w = IO.pipe
[Attr.new, Own.new, r].each do |x|
  y = set(x, 3)
  p y.equal?(x) ? :self : y, x.timeout
  y = set_named(x, 4)
  p y.equal?(x) ? :self : y, x.timeout
  y = set_list(x, 5)
  p y.equal?(x) ? :self : y, x.timeout
  p assign(x, 6), x.timeout
end
r.close
w.close
