# A String stored through `recv.first[key]` on a boxed receiver: `first` is
# an Array's too, so the attr readers of that name bound nothing, and the
# store may reach a Struct with a String member (Etc::Group's): refused.
require "etc"
class Rows
  attr_reader :first
  def initialize = @first = {}
end
class Holder
  def initialize(rows)
    @rows = rows
  end
  def put(key, value)
    instance_variable_get(:@rows).first[key] = value
  end
end
h = Holder.new([Etc.getgrgid(Process.gid)])
h.put("mem", "x".dup)
p Rows.new.first
