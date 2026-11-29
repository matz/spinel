# A constant holding one of several classes names no single class: the
# instance readers of the name do not bound a store through it, where the
# `class << self` readers of the classes it may hold answer the call
Rec = Struct.new(:name, :mem)
class Ctx
  def initialize = @comp_line = "ls"
  def fetch(n) = instance_variable_get(:"@#{n}")
end
class A
  @dirs = Rec.new("a", [])
  class << self
    attr_reader :dirs
  end
end
class B
  @dirs = Rec.new("b", [])
  class << self
    attr_reader :dirs
  end
end
class Registry
  attr_reader :dirs
  def initialize = @dirs = {}
end
REG = Registry.new
K = ARGV.empty? ? A : B
def put(k, v)
  path = v.to_s
  K.dirs[k] = path
end
pairs = [["home", "/home"], [:sym, "x"]]
pairs.each { |k, v| put(k, v) }
puts REG.dirs.size, Ctx.new.fetch("comp_line")
