# A splat converts where it is written, before the next operand.
class Source
  def initialize(tag)
    p tag
  end

  def to_a
    p :to_a
    [1]
  end

  def to_hash
    p :to_hash
    {x: 2}
  end

  def to_proc
    p :to_proc
    proc { 3 }
  end
end

def consume(*args, **keys, &block)
  p args, keys, block.call
end

consume(*Source.new(:first), **Source.new(:second), &Source.new(:third))

class Target
  def initialize(*args, **keys)
    p args, keys
  end

  def self.hidden(...) = :unreachable
  private_class_method :hidden
end

value = Source.new(:value)
Target.new(*value, **value, &value)
begin
  Target.hidden(*value, **value, &value)
rescue NoMethodError => error
  p error.name
end

class Broken
  def to_hash
    p :broken
    raise "stop"
  end
end

begin
  consume(*value, **Broken.new, &Source.new(:skipped))
rescue RuntimeError => error
  p error.message
end
