class Hash
  def cx = size
  def hi = 0
end
def f(o) = (o.is_a?(String) || o.is_a?(Hash)) ? (t = o; t.frozen? ? t.cx : t.hi) : [o]
p f({a: 1}), f(3)
def g(o) = (o.is_a?(String) || o.is_a?(Hash)) ? (t = o; t.cx) : "s#{o}"
p g({a: 1, b: 2}), g(4)
def k(o) = (o.is_a?(Hash) || o.is_a?(Array)) ? (o.frozen? ? o.cx : o.hi) : o * 2
p k({}), k(5)
begin
  p f("str")
rescue NoMethodError => e
  puts e.message
end
