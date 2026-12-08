# spinel: reject-define-method-name
# The String parameter is put in an Array local, then `s << "z"` is left
# to run as written; the if then reads the String through the Array. The
# run must not decide the if on the bytes it held before (CRuby defines no
# method): the define_method in it is refused.
class Foo
  def self.mk(n, s)
    a = [s]
    s << "z"
    if a[0] == "ab"
      define_method(n) { s }
    end
  end
  mk :x, "a" + "b"
end
p Foo.instance_methods(false)
