# A bare **nil supplies no keywords. A nil returned by to_hash is invalid.
class Empty
  def to_hash
    p :convert
    nil
  end
end

class Target
  class Wrong
    def to_hash
      p :convert
      42
    end
  end

  def initialize(*args, **keys)
    p :constructed
  end

  def self.hidden(...) = :unreachable
  private_class_method :hidden
end

def consume(*args, **keys, &block)
  p keys
end

def later
  p :block
  proc { 3 }
end

begin
  consume(**Empty.new, &later)
rescue TypeError => error
  p error.message
end

begin
  Target.new(*[1], **Target::Wrong.new, &later)
rescue TypeError => error
  p error.message
end

begin
  Target.hidden(**Target::Wrong.new, &later)
rescue TypeError => error
  p error.message
end

# Explicit invocation keeps its ordinary result.
consume(**Empty.new.to_hash)
p Target::Wrong.new.to_hash

# An inherited method sees its receiver through the parent's type.
class Parent
  def operand
    p :operand
    self
  end

  def to_hash
    p :convert
    42
  end

  def run
    consume(**operand, &later)
  rescue TypeError => error
    p error.message
  end
end

class Child < Parent
end

Parent.new.run
Child.new.run
