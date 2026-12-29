# x&.m(*list) of a builtin's method: the list is spread, whatever its length
def list(*a) = a
def say(s) = (puts s; s)
def try
  yield
rescue NoMethodError, ArgumentError, IndexError => e
  "#{e.class}: #{e.message}"
end
def typed(a, h, s)
  p a&.fetch(*list(1)), a&.fetch(*list(9, :none)), a&.include?(*list(5)), a&.count(*list), a&.count(*list(1))
  p a&.first(*list), a&.first(*list(2)), a&.index(*list(5)), a&.values_at(*list(0, 1)), a&.join(*list("-"))
  p h&.fetch(*list(:a)), h&.fetch(*list(:z, 0)), h&.key?(*list(:a)), h&.dig(*list(:a))
  p s&.index(*list("b")), s&.index(*list("b", 2)), s&.sub(*list("a", "z")), s&.start_with?(*list("x", "a"))
  p s&.split(*list("b")), s&.ljust(*list(6, ".")), s&.delete(*list("a"))
end
typed([1, 5, 1], { a: 1 }, "abab")
typed(nil, nil, nil)

def boxed(x)
  p try { x&.fetch(*list(1)) }, try { x&.fetch(*list(9, :none)) }, try { x&.include?(*list(5)) }
  p try { x&.count(*list) }, try { x&.first(*list(1)) }
end
[[1, 5], { 1 => 2, 9 => 8 }, 1..6, nil].each { |x| boxed(x) }

# the wrong count, a block, an operator and an index
a = [1, 2]
none = [nil].first
p try { a&.fetch(*list) }, try { a&.fetch(*list(1, 2, 3)) }
p a&.fetch(*list(7)) { |i| i * 2 }
p a&.[](*list(0, 2)), a&.+(*list([3])), none&.[](*list(0))

# the receiver runs once and first; nil's arguments do not run
def recv(v) = (puts "receiver"; v)
p recv([4, 5])&.fetch(*list(say(1)))
p recv(nil)&.fetch(*list(say(1)))
p recv({ b: 3 })&.fetch(say(:b), *list(say(0)))
p recv(nil)&.fetch(say(:b), *list(say(0)))
x = [1, 2, 3]
p x&.fetch(*(x = nil; list(2)))
