def t(on)
  p(on ? (yield) : nil)
end
def u = yield
x = 5.0
t(true) { x /= :a } rescue puts "TypeError 1"
t(true) { x += "s" } rescue puts "TypeError 2"
n = 5
t(true) { n -= :a } rescue puts "TypeError 3"
t(true) { n <<= "a" } rescue puts "TypeError 4"
t(true) { n &= 1.5 } rescue puts "TypeError 5"
p(u { x *= [1] }) rescue puts "TypeError 6"
$g = 3
t(true) { $g += nil } rescue puts "TypeError 7"
class C
  def initialize = @v = 2
  def go = (yield)
  def run = go { @v -= :z }
end
begin
  p C.new.run
rescue TypeError => e
  puts "TypeError 8: #{e.message}"
end
p [x, n, $g]
