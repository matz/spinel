# Range#step(n) with a block over a Range of objects walks from the begin
# by the begin's own `+ n` and answers the Range, on a boxed Range of Dates
# and on a typed Range of the program's objects alike.
require "date"

r = Date.new(2024, 1, 1)..Date.new(2024, 1, 10)
x = r.step(4) { |d| print d.day, " " }
puts
p x.equal?(r)
r.step(2) { |d| print d.day, " " }
puts
(Date.new(2024, 1, 1)...Date.new(2024, 1, 10)).step(3) { |d| print d.day, " " }
puts
(Date.new(2024, 1, 10)..Date.new(2024, 1, 1)).step(-3) { |d| print d.day, " " }
puts
r.step(-1) { |d| print d.day, " " }
puts "(none)"
(Date.new(2024, 1, 1)..).step(5) { |d| print d.day, " "; break if d.day > 10 }
puts
p r.step(3).map(&:day)
p (r % 3).map(&:day)
p((Date.new(2024, 1, 10)..Date.new(2024, 1, 1)).step(-3).map(&:day))
begin
  (..Date.new(2024, 1, 1)).step(1) { |d| p d }
rescue ArgumentError => e
  p e.message
end

# a parameter that takes an Integer Range as well
def walk(rng, n)
  out = []
  rng.step(n) { |v| out << v }
  out
end
p walk(1..10, 3)
p walk(Date.new(2024, 2, 1)..Date.new(2024, 2, 9), 4).map(&:day)

class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ = V.new(n + 1)
  def +(k) = V.new(n + k)
end

v = V.new(1)..V.new(10)
y = v.step(3) { |e| print e.n, " " }
puts
p y.equal?(v)
p v.step(4).map(&:n)
p (v % 5).map(&:n)
