# spinel: reject-define-method-name
# `s << "z"` is left to run as written, so the String parameter it changes
# no longer equals "ab" there; the run must not decide the if on the bytes
# it held before (CRuby defines no method). The if is left as written, and
# the define_method in it is refused.
class Foo
  def self.mk(n, s)
    s << "z"
    if s == "ab"
      define_method(n) { s }
    end
  end
  mk :x, "a" + "b"
end
p Foo.instance_methods(false)
