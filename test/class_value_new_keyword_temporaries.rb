# spinel: gc-stress
# The builtin fallback's keyword hash must not allocate between making
# a temporary instance and reading its class for a user constructor.
class Item
  attr_reader :value
  def initialize(value:, &block)
    @value = block ? block.call(value) : value
  end
end

class Child < Item; end
p Item.new(value: 3).class.new(value: 4) { |x| x + 1 }.value
p Child.new(value: 1).class.new(value: 2).value

# A String subclass and a builtin take the same boxed argument list.
class Label < String; end
def step(x)
  p x
  x
end
[Label, String].each do |k|
  s = k.new(step("abc"), capacity: step(9))
  p s, s.class
end

def keywords
  p :keywords
  {capacity: 8}
end
def make_block
  p :block
  proc { 0 }
end
[String].each { |k| p k.new("x", **keywords, &make_block) }

# Convert a boxed keyword splat once, before evaluating the block.
class Options
  def to_hash
    p :convert
    {capacity: 7}
  end
end
[String].each { |k| p k.new("y", **[Options.new, 0].first, capacity: step(9), &make_block) }

[Time].each do |k|
  opts = {in: "+01:00"}
  p k.new(2020, **opts, &(opts.clear; proc { 0 })).utc_offset
end
