# A present member receives the rest of the path only if it can dig.
Pair = Struct.new(:left, :right)
record = Pair.new(7, [{ x: 12 }])
p record.dig(:right, 0, :x), record.dig(:absent, 0), record.dig(0)
p Pair.new(nil, false).dig(0, :key)
begin
  record.dig(0, :key)
rescue TypeError => error
  p error.message
end
class Target
  def dig(*path)
    path
  end
end
p Pair.new(Target.new, 1).dig(:left, :a, :b)

# Claiming to respond does not provide a method. Reopening the same
# class with a real dig then works through all three containers.
class Integer
  def respond_to?(name, *)
    name == :dig || super
  end
end
begin
  record.dig(:left, :key)
rescue TypeError => error
  p error.message
end
class Integer
  def dig(*path) = path
end
class String
  def dig(*path) = [self, path]
end
[7, "s"].each do |v|
  p Pair.new(v, nil).dig(:left, :a, :b)
  p [v].dig(0, :a, :b)
  p({ x: v }.dig(:x, :a, :b))
end

# The receiver outlives its slot when respond_to? removes it before dig.
class Removed
  def initialize(parent)
    @parent = parent
    @value = "kept".dup
  end
  def respond_to?(name, *)
    @parent.clear
    true
  end
  def dig(key)
    [@value, key]
  end
end
parent = []
parent << Removed.new(parent)
p parent.dig(0, :x), parent
