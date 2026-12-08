# A to_s or inspect of a module included into Object supers into Kernel's:
# the default text of the object, with its instance variables for inspect.
module M
  def to_s = "M:" + super
  def inspect = "I:" + super
end
Object.include(M)
class Foo; end
class Bar; def initialize; @a = 1; end; end
class Own; def to_s = "own"; end
o = Object.new
p o.to_s[0, 11], o.inspect[0, 11]
p Foo.new.to_s[0, 8], Foo.new.inspect[0, 8]
p Bar.new.inspect.sub(/0x\h+/, "XX")
p Own.new.to_s, "#{Own.new}", "#{Foo.new}"[0, 8]
p "s".to_s, :a.inspect, 5.to_s, nil.to_s, nil.inspect, [1].inspect, 1.5.to_s, (1..2).to_s, true.to_s
p Object.to_s, Foo.inspect, M.to_s, Comparable.inspect
puts Foo.new.to_s[0, 8]
class Kid < Bar; def initialize; super; @b = "x"; end; end
p Kid.new.inspect.sub(/0x\h+/, "XX"), [Kid.new].inspect.sub(/0x\h+/, "XX")
S = Struct.new(:a)
p S.new(1).to_s, S.new(1).inspect
e = RuntimeError.new("boom")
p e.to_s, e.inspect
