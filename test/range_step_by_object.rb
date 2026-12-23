class Bar
  def to_int = 2
end
class Baz
  def coerce(o) = [o, 3]
end
class Qux; end
def t
  r = yield
  p r
rescue => e
  puts "#{e.class}: #{e.message}"
end
t { (1..10).step(Bar.new).class }
t { (1...10).step(Bar.new).size }
t { (1..10).step(Bar.new).to_a }
t { (1..10).step(Bar.new) { |x| } }
t { ((1..10) % Bar.new).to_a }
t { (1..10).step(Qux.new).to_a }
t { (1..10).step(Qux.new) { |x| } }
t { (1.0..2.0).step(Bar.new).to_a }
t { (1..).step(Bar.new).first(1) }
t { (1..).step(Bar.new).first(2) }
t { (1..10).step(Baz.new).first(3) }
t { (1..10).step(Baz.new).to_a }
t { (1...10).step(Baz.new).to_a }
t { (1..10).step(Baz.new).map { |x| x * 2 } }
t { (10..1).step(Baz.new).to_a }
t { (1..1).step(Baz.new).to_a }
t { (1...1).step(Baz.new).to_a }
t { (1..10).step(Baz.new) { |x| print x, " " } }
t { (1..).step(Baz.new) { |x| break x if x > 5 } }
t { 1.step(10, Bar.new).to_a }
t { 1.step(10, Baz.new) { |x| } }
t { (1..10).step("x").to_a }
