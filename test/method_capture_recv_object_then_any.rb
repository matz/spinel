# A Method captured on a local a block that never runs writes an object of
# the program's to, among builtin values: the wrapper made again for the
# value it is binds each of them, as CRuby's does.
vals = [/a/, ArgumentError.new("x"), KeyError.new, "s"]
vals.each do |v|
  m = v.method(:initialize)
  ARGV.each { v = Struct.new(:a).new(1) }
  p m.name
end
class Pt
  def initialize(x) = @x = x
  def show = "pt"
end
[1.5, "t", :s].each do |v|
  m = v.method(:to_s)
  ARGV.each { v = Pt.new(1) }
  p m.call
end
