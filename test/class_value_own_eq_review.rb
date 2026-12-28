# A class's own `==` that takes a block still answers a class-value
# comparison; a private class-side `==` answers `!=` beside a public one
# (BasicObject#!= calls it), and a Struct's boxed member comparison keeps
# identity first.
class Blk
  def self.==(other, &blk); blk.nil?; end
end
p Blk == Blk
p Blk == String

class Priv
  def self.==(o) = false
  private_class_method :==
end
class Pub
  def self.==(o) = true
end
[Priv, Pub].each { |k| p k != k }
p Priv != Priv
p Pub != Pub

class Key
  def self.==(o) = false
end
S = Struct.new(:k)
a = S.new(Key)
b = S.new(Key)
p a == b
p [a] == [b]
p a.eql?(b)
