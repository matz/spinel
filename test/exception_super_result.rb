# The result of super has the type of the method on StandardError.
class StandardError; def badge = 1; end
class ZeroDivisionError; def badge = super + 8; end
class Child < ZeroDivisionError; end

p (raise ZeroDivisionError rescue $!).badge
p (raise Child rescue $!).badge
p (raise RangeError rescue $!).badge

# An explicit argument and a forwarded one pass through different
# reopened ancestors. The receiver can also be a program subclass.
class StandardError
  def number(x) = x + 1
end
class IndexError
  def number(x) = super(x * 2) + 10
end
class KeyError
  def number(x) = super + 100
end
class Specific < KeyError
  def number(x) = super + 1000
end
p (raise IndexError rescue $!).number(4)
p (raise KeyError rescue $!).number(5)
p Specific.new.number(6)
