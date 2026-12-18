# A single dispatch can call a user method or the builtin Hash method.
# The Hash takes the same argument list and conflict Proc.
class Alternate
  def merge(*sources)
    p sources
    yield :other, :old, :new
  end
  def update(*sources)
    p sources
    yield :update, :old, :new
  end
end

def read(h, sources, &block)
  h.merge(*sources, &block)
end

def write(h, sources)
  h.update((puts "first"; {1 => 3}), *sources, &(puts "proc"; proc { |_, old, value| [old, value] }))
end

h = {1 => 2}
sources = [{1 => 3}, {1 => 4}]
[Alternate.new, h].each do |receiver|
  p read(receiver, sources) { |key, old, value| [key, old, value] }
  p h
  p write(receiver, sources)
  p h
end

# Later operands and the conflict block can mutate a splat's array.
[Alternate.new, {1 => 2}].each do |receiver|
  list = [{1 => 3}, {1 => 4}]
  p receiver.merge(*list, (list.clear; {1 => 5})) { |_, old, value| [old, value] }
  rest = [{1 => 3}, {1 => 4}]
  p receiver.merge(*rest) { |_, old, value| rest[1] = {1 => 9}; [old, value] }
end

# A later splat can run user code even when its operand is a local read.
class LaterSources
  def initialize(first)
    @first = first
  end
  def to_a
    @first.clear
    [{x: 3}]
  end
end
[Alternate.new, {x: 1}].each do |r|
  a = [{x: 2}]
  b = [LaterSources.new(a), 42].first
  p r.merge(*a, *b) { |_, old, value| [old, value] }
  p a
end
