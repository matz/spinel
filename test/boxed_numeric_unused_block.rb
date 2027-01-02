# A number's method with arguments leaves the block it is handed unused, as the
# ones without arguments do: on a receiver of no known class the call was a
# NoMethodError, or answered nil.
def try(w)
  r = yield
  puts "#{w} #{r.inspect}"
rescue => e
  puts "#{w} #{e.class} #{e.message}"
end
def side(x) = (puts "side #{x}"; x)
def go(t, b, k)
  try(:round) { t.round(side(1), &b) }
  try(:half) { t.round(1, half: :even, &b) }
  try(:split) { t.round(1, **k, &b) }
  try(:fdiv) { t.fdiv(side(2), &b) }
  try(:pow) { t.pow(2, 5, &b) }
  try(:digits) { t.digits(10, &b) }
  try(:gcd) { t.gcd(4, &b) }
  try(:bits) { t.allbits?(3, &b) }
  try(:truncate) { t.truncate(1, &b) }
end
class Conv
  def to_proc = (puts "conv"; ->(x) { x })
end
go(25, nil, { half: :up })
go(2.25, :to_s, { half: :down })
go(Rational(9, 4), ->(x) { x }, {})
go(7, Conv.new, {})
go([1], nil, {})
go(7, 3, {})

# a class of the program's that takes the block keeps it
class Money
  def initialize(c) = @c = c
  def floor(n, &b) = b ? b.call(@c, n) : [:none, n]
  def quo(n) = block_given? ? yield(n) : n
end
def own(t, b) = p(t.floor(1, &b), t.quo(2, &b))
own(Money.new(3), ->(*a) { a })
own(Money.new(3), nil)
own(2.25, nil)

# the same through a name known only at run time
def send_on(t, n, a, k, b) = t.public_send(n, *a, **k, &b)
p send_on(2.5, :round, [], { half: :even }, nil)
p send_on([1, 2], :map, [], {}, ->(x) { x + 1 })
