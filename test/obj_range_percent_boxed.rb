# % on a boxed Range of objects steps through it as its step(n) does, by
# its begin's own `+ n`: Dates and a class of the program's own.
require "date"
def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
d1 = Date.new(2024, 1, 1)
d10 = Date.new(2024, 1, 10)
t { ([d1..d10, 5][0] % 3).map(&:day) }
t { ([d1...d10, 5][0] % 4).map(&:day) }
h = {r: d1..d10, n: 1}
t { (h[:r] % 5).map(&:day) }
t { ([d1..d10, 5][0] % 0).map(&:day) }
t { ([d1..d10, 5][0] % -2).map(&:day) }
x = [d1..d10, 5][0]
t { (x % 3).each { |d| print d.day, " " }; nil }
# (the Range's own Enumerator: each answers the Range, its size is unknown,
# and it shows the Range and the call)
t { (x % 3).each { }.equal?(x) }
t { (x % 3).size }
t { (x % 3).inspect.end_with?("..#{d10.inspect}:%(3)>") }
t { x.step(3).inspect.end_with?("..#{d10.inspect}:step(3)>") }
# (a receiver that may hold an Integer Range as well)
y = ARGV.size > 5 ? (1..10) : (d1..d10)
t { (y % 3).inspect.end_with?(":%(3)>") }

class V
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def +(n) = V.new(v + n)
  def succ = V.new(v + 1)
end
t { ([V.new(1)..V.new(8), 5][0] % 3).map(&:v) }
t { ((V.new(1)..V.new(8)) % 3).inspect.end_with?(":%(3)>") }
