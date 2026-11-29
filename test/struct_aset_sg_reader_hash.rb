# A Hash a module keeps behind a `class << self` attr reader, filled through
# the reader with a String under a key the analysis cannot type, in a program
# that also reflects on an ivar by a computed name (so no class fact bounds
# the reader's value) and has a Struct with a member of another fixed type.
# The followed walk reaches the reader's class-level ivar and its `{}`, so
# the store is a Hash's, not a Struct member's.
Rec = Struct.new(:name, :mem)
class Ctx
  def initialize = @comp_line = "ls"
  def fetch(n) = instance_variable_get(:"@#{n}")
end
module Reg
  @dirs = {}
  class << self
    attr_reader :dirs
  end
end
def put(k, v)
  path = v.to_s
  Reg.dirs[k] = path
end
pairs = [["home", "/home"], [:sym, "x"]]
pairs.each { |k, v| put(k, v) }
r = Rec.new("staff", ["a", "b"])
puts Reg.dirs.size, Reg.dirs["home"], Reg.dirs[:sym], r.mem.size, Ctx.new.fetch("comp_line")
