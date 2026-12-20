# A Method-making builtin bound at run time (Kernel#method) ignores a
# block, as CRuby's does: called with one or without, on receivers of
# several classes and a run-time name, it answers the same Method.
class Pt
  def initialize(x) = @x = x
  def x = @x
  def twice = @x * 2
end
class Name
  def initialize(s) = @s = s
  def size = @s.size
end
objs = [Pt.new(3), Name.new("abcd"), Pt.new(5)]
names = [:x, :size, :twice]
names = names.reverse if ARGV.size > 3
objs.each_with_index do |o, i|
  m1 = Kernel.instance_method(:method).bind_call(o, names[i])
  m2 = Kernel.instance_method(:method).bind_call(o, names[i]) { raise "never yielded" }
  p [m1.call, m2.call, m1.name, m2.name, m1 == m2]
end
