# An or-write of an empty literal over a local that holds only nil, or
# nothing yet, passed where another call passes a String: the parameter
# holds the Array as it is
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
[7].each { |v| Box.new((value ||= [])).v << v; p value }
[8].each { |v| w = nil; p Box.new((w ||= [])).v }
def id(v) = v
p(id([7]).each { |v| Box.new((acc ||= [])).v << v })
def f
  (buf ||= []) << 1
  buf
end
p f
