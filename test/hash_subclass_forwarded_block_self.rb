# A Hash default block forwarded through an inlined Hash subclass initialize
# (super(&b)) or helper method (Hash.new(&b)) reads the caller's self and
# locals, for heap classes, value-typed classes, same-class calls, nested
# default blocks, and module-included methods.

class SubHash < Hash
  def initialize(&b)
    super(&b)
  end
end

class AnonSubHash < Hash
  def initialize(&)
    super(&)
  end
end

class RenamedSubHash < Hash
  def initialize(x, &b)
    tmp = x + 100
    @extra = tmp
    super(&b)
  end
end

class DualHash < Hash
  def initialize(tag, &b)
    @tag = tag
    if b
      super(&b)
    else
      super() { |h, k| h[k] = "own:#{@tag}:#{k}" }
    end
  end

  def child_with_caller
    DualHash.new("child") { |h, k| h[k] = "caller:#{@tag}:#{k}" }
  end
end

class HeapHolder
  def initialize(seed)
    @seed = seed
  end

  def bump
    @seed += 1
  end

  def label(k) = "#{@seed}:#{k}"

  def make_sub
    SubHash.new { |h, k| h[k] = @seed }
  end

  def make_anon
    AnonSubHash.new { |h, k| h[k] = label(k) }
  end

  def make_renamed
    tmp = 5
    RenamedSubHash.new(1) { |h, k| h[k] = @seed + tmp }
  end

  def make_nested
    SubHash.new { |h, k| h[k] = SubHash.new { |h2, k2| h2[k2] = "#{@seed}:#{k}:#{k2}" } }
  end
end

class ValueHolder
  def initialize(seed)
    @seed = seed
  end

  def make_sub
    SubHash.new { |h, k| h[k] = @seed }
  end
end

class InnerHelper
  def make(&b) = Hash.new(&b)
end

class OuterHelper
  def wrap(&b) = InnerHelper.new.make(&b)
end

class HelperCaller
  def initialize(v)
    @v = v
  end

  def bump
    @v += 1
  end

  def make_one = InnerHelper.new.make { |h, k| h[k] = @v }
  def make_two = OuterHelper.new.wrap { |h, k| h[k] = @v * 2 }
end

class ValueHelperCaller
  def initialize(v)
    @v = v
  end

  def make_one = InnerHelper.new.make { |h, k| h[k] = @v }
end

class SameBox
  def initialize(tag)
    @tag = tag
  end

  def make(&b)
    Hash.new(&b)
  end

  def make_from(other)
    other.make { |h, k| h[k] = "#{@tag}:#{k}" }
  end
end

module InitMod
  def initialize(&b)
    super(&b)
  end
end

class ModHash < Hash
  include InitMod
end

module MakeMod
  def make_mod_hash
    ModHash.new { |h, k| h[k] = "#{@prefix}:#{k}" }
  end
end

class ModHolder
  include MakeMod

  def initialize(prefix)
    @prefix = prefix
  end
end

hh = HeapHolder.new(7)
hh.bump
p hh.make_sub[:a]
p hh.make_anon[:b]
p hh.make_renamed[:c]
p hh.make_nested[:x][:y]

p ValueHolder.new(42).make_sub[:k]

hc = HelperCaller.new(9)
hc.bump
p hc.make_one[:a], hc.make_two[:b]
p ValueHelperCaller.new(11).make_one[:a]

d = DualHash.new("parent")
p d[:x], d.child_with_caller[:y]

a = SameBox.new("A")
b = SameBox.new("B")
p a.make_from(b)[:k]

p ModHolder.new("m").make_mod_hash[:k]

s = 0
200.times do |i|
  vh = ValueHolder.new(i)
  h = vh.make_sub
  _pad = "x" * 64
  s += h[:k]
end
p s
