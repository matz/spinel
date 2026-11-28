# A String stored through `recv.aliases[key]` on a boxed receiver, where the
# attr's ivar is set from an initialize argument nothing bounds: the walk
# does not follow such an argument, so the store may reach a Struct with a
# String member (Etc::Group's): refused.
require "etc"
class State
  attr_reader :aliases
  def initialize(a) = @aliases = a
end
class Holder
  def initialize(x)
    @x = x
    @state = State.new(instance_variable_get(:@x))
  end
  def put(key, value)
    instance_variable_get(:@state).aliases[key] = value
  end
end
Holder.new({}).put("k", "v".dup)
Holder.new(Etc.getgrgid(Process.gid)).put("mem", "x".dup)
