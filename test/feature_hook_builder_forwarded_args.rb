# A builder's include skips a hook that only passes the class on. These hooks
# do so through a default, a rest, a keyword rest, a block parameter or a return.
module A
  def self.append_features(base, args = [base])
    super(*args)
  end
  def a = "a"
end
p Class.new { include A }.new.a

module B
  def self.append_features(base)
    return (super(base); nil)
  end
  def b = "b"
end
p Class.new { include B }.new.b
SB = Struct.new(:x) { include B }
p SB.new(1).b

module C
  def self.append_features(base, o = {}, b = nil, *r, **k, &blk)
    super(base, *r, **o, **k, &b)
  end
  def c = "c"
end
p Class.new { include C }.new.c

module D
  def self.append_features(*a) = super(*a)
  def d = "d"
end
p Class.new { include D }.new.d

module E
  def self.append_features(base, x = { a: 1, "s" => 2, 3 => nil }) = super(base)
  def e = "e"
end
p Class.new { include E }.new.e

module F
  def self.append_features(base, &blk) = super(base, &blk)
  def f = "f"
end
p Class.new { include F }.new.f

module G
  def self.append_features(base, ...) = super(base, ...)
  def g = "g"
end
p Class.new { include G }.new.g

module H
  def self.append_features(...) = super(...)
  def h = "h"
end
p Class.new { include H }.new.h
