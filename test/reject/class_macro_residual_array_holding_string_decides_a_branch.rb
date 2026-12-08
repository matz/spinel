# spinel: reject-define-method-name
# A method of the program's is handed an Array holding the String
# parameter, in a statement left to run as written, and appends to the
# String through it; the if then reads the String. The run must not decide
# the if on the bytes it held before (CRuby defines no method): the
# define_method in it is refused.
class Reg
  def self.add(a) = a[0] << "z"
end
class Foo
  def self.mk(n, s)
    a = [s]
    Reg.add(a)
    if s == "ab"
      define_method(n) { s }
    end
  end
  mk :x, "a" + "b"
end
p Foo.instance_methods(false)
