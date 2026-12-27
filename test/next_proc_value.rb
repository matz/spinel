# A block's next may hand its method a Proc.
def y = yield
f = y { next ->(x) { p x } }
f.call("s")
f.call(1)
f = y { next proc { |a, b| p [a, b] } }
f.call([1, "t"])
f = y { next lambda { p :none } }
f.call

def pick(n)
  r = yield n
  r
end
[1, 2, 3].each do |i|
  g = pick(i) { |n| next ->(x) { [n, x] } if n < 3; ->(x) { [x, n] } }
  p g.call("a")
end
g = pick(1) { |n| next if n > 1; ->(x) { x } }
p g.call("b")
g = pick(2) { |n| next if n > 1; ->(x) { x } }
p g
g = pick(1) { |n| next "s" if n > 1; ->(x) { x } }
p g.call(2.5)

def through(&b) = b.call(3)
p through { |n| next ->(x) { x * n } }.call(4)
p through { |n| next ->(x) { [x] * n } if n; nil }.call("c")

def held
  fs = []
  5.times { |i| fs << yield(i) }
  GC.start
  fs.map { |h| h.call("x") }
end
p held { |i| next ->(s) { s * i } if i.even?; ->(s) { "#{s}#{i}" } }
z = ->(n) { next ->(x) { [x, n] } if n > 0; ->(x) { x } }
p z.call(1).call("q"), z.call(0).call("r")
