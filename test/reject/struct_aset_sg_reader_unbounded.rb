# The `class << self` reader's ivar also takes a Struct through a writer the
# program calls: the store through the reader may reach the Struct's member
Rec = Struct.new(:name, :mem)
class Ctx
  def initialize = @comp_line = "ls"
  def fetch(n) = instance_variable_get(:"@#{n}")
end
module Reg
  @dirs = {}
  class << self
    attr_reader :dirs
    def load(h) = @dirs = h
  end
end
def put(k, v)
  path = v.to_s
  Reg.dirs[k] = path
end
Reg.load(ARGV.empty? ? {} : Rec.new("x", []))
pairs = [["home", "/home"], [:sym, "x"]]
pairs.each { |k, v| put(k, v) }
r = Rec.new("staff", ["a", "b"])
puts r.mem.size, Ctx.new.fetch("comp_line")
