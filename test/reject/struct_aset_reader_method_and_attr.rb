# A String stored through `recv.aliases[key]` on a boxed receiver, where a
# method of one class answers `aliases` with a Hash and an attr of another
# holds a Struct with a String member (Etc::Group): the attr answers the call
# too, so the store may reach the Struct: refused.
require "etc"
class Other
  def aliases = {}
end
class State
  attr_reader :aliases
  def initialize = @aliases = Etc.getgrgid(Process.gid)
end
class Holder
  def initialize(s)
    @s = s
  end
  def put(key, value)
    instance_variable_get(:@s).aliases[key] = value
  end
end
Holder.new(Other.new).put("k", "v".dup)
Holder.new(State.new).put("mem", "x".dup)
