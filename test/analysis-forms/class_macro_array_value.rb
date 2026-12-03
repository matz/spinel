# A class-body macro whose define_method block captures an Array argument:
# the block reads the local the call writes once where it stands, so every
# instance sees the one Array the call made, and each call its own.
class Base
  def self.mk(n, v) = define_method(n) { v }
end
class Foo < Base
  mk :a, [1, 2]
  mk :b, [1, 2]
end
f = Foo.new
f.a << 3
p f.a
p Foo.new.a, f.b
p f.a.equal?(Foo.new.a), f.a.equal?(f.b)
