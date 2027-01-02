# spinel: share
# With `BasicObject#==` reopened, `nil === x` and typed-nil comparisons must
# compile and match Ruby semantics without passing a boxed value as BasicObject*.

class BasicObject
  def ==(o) = equal?(o)
end

p(nil === 5)
p(nil === nil)

class A
  def ==(o) = o.is_a?(A)
end

def f(x) = x == nil
def g(x) = x != nil
def h(x) = x === nil

p f(A.new), f(nil), g(A.new), g(nil), h(A.new), h(nil)
