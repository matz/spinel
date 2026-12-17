# spinel: gc-stress
# A bare super forwards positionals to initialize around its rest and posts,
# and forwards keywords by name, including in an inherited self.new.
class Wrap
  def self.new(x, y:) = super
  def initialize(prefix = 1, *middle, last, y:)
    p [prefix, middle, last, y]
  end
end
class Child < Wrap
end
Wrap.new("abc", y: 2)
Child.new(2.5, y: 3)

class Ordered
  def self.new(a:, b:) = super
  def initialize(b:, a:) = p [a, b]
end
Ordered.new(a: "abc", b: 2)

class Packed
  def self.new(x, y, tag:, &block) = super
  def initialize(*args, **keys, &block)
    p [args, keys, block.call(args.first)]
  end
end
Packed.new("abc", 2, tag: :ok) { |s| s.upcase }

class Forwarded
  def self.new(...) = super
  def initialize(x = 0, *r, last, k:) = p [x, r, last, k]
end
Forwarded.new("hi", k: 2)
Forwarded.new(1, 2, 3, k: 4)

class Empty
  def self.new(*args, **opts) = super
end
begin
  Empty.new(a: 1, b: 2)
rescue ArgumentError => e
  p e.message
end

class OverrideBlock
  def self.new(x)
    super { |n| n + 5 }
  end
  def initialize(x, &block) = p block.call(x)
end
OverrideBlock.new(4) { |n| n + 1 }
OverrideBlock.new(4)

class SharedBlock
  def self.new(x, &block)
    block.call(x)
    super
  end
  def initialize(x) = yield [x, x]
  def self.bare = new(2) { |v| p v }
  def self.explicit = self.new(3) { |v| p v }
end
SharedBlock.new(1) { |v| p v }
SharedBlock.bare
SharedBlock.explicit
