# `REG.dirs[k] = str` where the constant holds an instance and `dirs` is its
# class's attr reader of a Hash: the instance reader bounds the store, as it
# does through a local holding the same object.
Rec = Struct.new(:name, :mem)
class Ctx
  def initialize = @comp_line = "ls"
  def fetch(n) = instance_variable_get(:"@#{n}")
end
class Registry
  attr_reader :dirs
  def initialize = @dirs = {}
end
REG = Registry.new
def put(k, v)
  path = v.to_s
  REG.dirs[k] = path
end
pairs = [["home", "/home"], [:sym, "x"]]
pairs.each { |k, v| put(k, v) }
r = Rec.new("staff", ["a", "b"])
puts REG.dirs.size, REG.dirs["home"], r.mem.size, Ctx.new.fetch("comp_line")
