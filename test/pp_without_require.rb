# pp without `require "pp"` lays a value out as CRuby's does, which requires
# pp the first time Kernel#pp is called: a value wider than the line breaks
# across lines, and an object lists its instance variables sorted
Point = Struct.new(:x, :y)
class Obj
  def initialize
    @b = "two"
    @a = 1
  end
end

pp ["a" * 30, "b" * 30, "c" * 30]
pp Point.new(1, [2, 3])
pp({ name: "x" * 40, list: (1..12).to_a })
x = pp(3, 4)
p x
def show(v) = Kernel.pp(v)
show([5, 6])
o = Obj.new
s = o.pretty_inspect
puts s.sub(/0x\h+/, "0x")
