# Integer#step told its limit or its step twice, or a keyword it does not
# take, in a program that defines a `>` of its own, and on a boxed Integer
class Foo
  def >(o) = true
end
p Foo.new > 1
def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
def k(x) = x
k("a")
n = 1
b = k(1)
t { n.step(5, to: 3, by: 1) { } }
t { b.step(5, to: 3, by: 1) { } }
t { 1.5.step(5, to: 3) { } }
t { 1.step(5, 1, by: 1) { } }
t { n.step(5, foo: 1) { } }
t { b.step(5, foo: 1, bar: 2) { } }
t { n.step(5, to: 3) }
t { n.step(3, by: 1) { |x| print x } }
t { 1.step(5, "123": 1) { } }
t { 1.step(5, "": 1, "a b": 2) { } }
t { 1.step(5, foo: 1, bar: 3, foo: 2) { } }
