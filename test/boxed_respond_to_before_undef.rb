# respond_to? on a boxed receiver before an undef of the method answers
# true: the undef has not run there.
class V
  def foo = 1
end
v = [V.new, 1][0]
p v.respond_to?(:foo)
class V
  undef_method :foo
end
p v.respond_to?(:foo)

class W
  def to_proc = proc { |x| x }
end
w = [W.new, 1][0]
p w.respond_to?(:to_proc)
p [5].map(&w)
class W
  undef_method :to_proc
end
p w.respond_to?(:to_proc)

class U
  def bar = 1
  undef_method :bar
end
u = [U.new, 1][0]
p u.respond_to?(:bar)
