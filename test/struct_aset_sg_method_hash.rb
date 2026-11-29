# `K.dirs[k] = str` where `dirs` is a class method answering a Hash, not an
# attr reader: the method's value bounds the store, so the Struct of another
# member type in the program is not taken as its receiver.
Rec = Struct.new(:name, :mem)
class Ctx
  def initialize = @comp_line = "ls"
  def fetch(n) = instance_variable_get(:"@#{n}")
end
module Reg
  @dirs = {}
  def self.dirs = @dirs
end
def put(k, v)
  path = v.to_s
  Reg.dirs[k] = path
end
pairs = [["home", "/home"], [:sym, "x"]]
pairs.each { |k, v| put(k, v) }
r = Rec.new("staff", ["a", "b"])
puts Reg.dirs.size, Reg.dirs["home"], r.mem.size, Ctx.new.fetch("comp_line")
