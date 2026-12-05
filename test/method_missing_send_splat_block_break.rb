# `break` in a block given to a call that reaches method_missing, which
# forwards it with `@o.__send__(m, *a, &b)` where @o holds a value of more
# than one type: the break leaves the call with its value.
class W
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
end

w = W.new([[1, 2, 3], "x"][0])
p(w.each { |x| break x * 10 if x > 1 })
p(w.map { |x| break :m if x > 1; x })
p(w.each { |x| x })

h = W.new({ k: [1, 2, 3] }[:k])
p(h.each { |x| break x * 10 if x > 1 })

class S
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.send(m, *a, &b)
end
s = S.new([[4, 5, 6], "y"][0])
p(s.each { |x| break x + 100 if x > 4 })

def first_big(w) = w.each { |x| break x * 10 if x > 1 }
p first_big(w)
p first_big(W.new([[0, 1], "z"][0]))
