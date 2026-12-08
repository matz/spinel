# A block answers a String parameter, an object the call site made. No one
# else holds it, so the class body's statements write it once and the
# block reads that one object: the caller's `<<` shows on the next call.
class Base
  def self.mk(n, s) = define_method(n) { s }
end
class Foo < Base
  mk :x, "v#{1}"
end
f = Foo.new
f.x << "!"
p f.x
