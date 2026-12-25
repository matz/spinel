# An instance of a subclass of a builtin converts through its class's to_ary where Ruby converts an Array operand.
class T < Time
  def to_ary = [3, 4]
end
class H < Hash
  def to_ary = [5]
end
class S < String
  def to_ary = [6]
end
class A < Array; end
class N < Time
  def to_ary = nil
end
def e = (p yield) rescue puts("#{$!.class}: #{$!.message}")
t = T.now
h = H.new
s = S.new("x")
a = A.new([8])
n = N.now
e { [1].product(t, h) }
e { [1].product(s) }
e { [1].product(a) }
e { [1].product(t, a, [9]) }
e { [1].product(n) }
e { ["q"].product(h) }
e { [1].product(h) { |x| p x } }
e { [1].product(t) { |x, y| p y } }
t = nil if ARGV.size == 0
e { [1].product(t) }
