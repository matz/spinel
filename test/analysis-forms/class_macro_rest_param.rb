# A class-body macro with a rest parameter its define_method block
# captures: the rest is one Array per call, which a statement of the macro
# and a later caller change, and which every instance shares.
class Base
  def self.mk(n, *rest)
    rest << 9
    define_method(n) { rest }
  end
  def self.sz(n, *rest) = define_method(n) { rest.size }
end
class Foo < Base
  mk :x, 1, 2
  mk :y
  sz :z, 1, 2
end
f = Foo.new
p f.x, f.y, f.z
f.x << 5
p Foo.new.x, f.x.equal?(Foo.new.x)
