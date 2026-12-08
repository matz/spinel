# spinel: reject-define-method-name
# A method of the program's is handed the String parameter through a
# splat of an Array local, in a statement left to run as written, and
# appends to it; the if then reads the String. The run must not decide the
# if on the bytes it held before (CRuby defines no method): the
# define_method in it is refused.
class Reg
  def self.add(x) = x << "z"
end
class Foo
  def self.mk(n, s)
    args = [s]
    Reg.add(*args)
    if s == "ab"
      define_method(n) { s }
    end
  end
  mk :x, "a" + "b"
end
p Foo.instance_methods(false)
