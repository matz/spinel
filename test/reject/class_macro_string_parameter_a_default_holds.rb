# spinel: reject-define-method-name
# A later default parameter holds the String parameter (`holder = [s]`):
# one object, which a fresh literal of its bytes in the class body would
# not be, so `s << "!"` would not show through `holder[0]`. The String
# parameter is not promoted, and the macro's define_method is refused.
class Foo
  def self.mk(n, s, holder = [s])
    define_method(n) { s << "!"; [s, holder, s.equal?(holder[0])] }
  end
  mk :x, "a" + "b"
end
p Foo.new.x
