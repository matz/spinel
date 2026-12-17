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

# A conversion can change an earlier read. A later keyword can change
# a hash whose entries have already been passed.
$zone = "+01:00"
class ZoneOptions
  def to_hash
    $zone = "+02:00"
    {}
  end
end
extra = [ZoneOptions.new, 0].first
blk = proc { 0 }
[Time].each do |k|
  p k.new(2020, in: $zone, **extra, &blk).utc_offset
  p $zone
  opts = {in: "+01:00"}
  p k.new(2020, **opts, precision: (opts[:in] = "+02:00"; 0), &blk).utc_offset
  p opts
end

class ZoneHash < Hash
  def initialize_copy(other)
    p :copy
    self
  end
end
zones = ZoneHash.new
zones[:in] = "+01:00"
zones.dup
boxed = [zones, nil].first
[Time].each do |k|
  p k.new(2020, **boxed, precision: step(0), &make_block).utc_offset
end

# Spreading the entries calls hash before the next keyword, once.
class Key
  def hash
    p :hash
    100
  end
end
bad = [{Key.new => 7}, 0].first
p :before
[Time].each do |k|
  begin
    k.new(2020, **bad, precision: step(0), &blk)
  rescue ArgumentError
    p :rejected
  end
end
