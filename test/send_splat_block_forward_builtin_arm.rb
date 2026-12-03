# A send by a name the run gives, forwarding its arguments with a splat and
# its block with &: each builtin arm splits on the splat's length and still
# answers for its name (Delegator#method_missing's __send__(m, *args, &block)).

def fwd(m, *a, &b) = [3, 1, 2].__send__(m, *a, &b)
p fwd(:first, 2)
p fwd(:first)
p fwd(:last, 2)
p fwd(:rotate)
p fwd(:rotate, 2)
p fwd(:size)
fwd(:each) { |x| print x }
puts
p fwd(:map) { |x| x * 2 }

def hfwd(m, *a, &b) = { a: 1, b: 2 }.__send__(m, *a, &b)
p hfwd(:fetch, :a)
p hfwd(:fetch, :z, 0)
p hfwd(:dig, :b)

def sfwd(m, *a, &b) = "abc".__send__(m, *a, &b)
p sfwd(:center, 7)
p sfwd(:center, 7, "*")
p sfwd(:ljust, 5, ".")
p sfwd(:upcase)

class Box
  def initialize(obj) = @obj = obj
  def method_missing(m, *args, &block) = @obj.__send__(m, *args, &block)
  def respond_to_missing?(m, priv) = @obj.respond_to?(m, priv)
end
b = Box.new([5, 6, 7])
p b.first
p b.first(2)
p b.last(1)
p b.select { |x| x > 5 }
p b.size
