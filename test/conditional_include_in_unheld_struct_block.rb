# A conditional include in the block of a Struct.new or Data.define whose
# class no constant holds, written inline or inside the value of a
# statement, brings the module where the condition holds.

module InlHi; def hi = "hi #{x}"; end
module InlBye; def bye = "bye #{x}"; end

o = Struct.new(:x) { include InlHi if ARGV.empty? }.new(1)
p o.hi

w = (k = Struct.new(:x) { include InlHi if ARGV.empty? }; k.new(2))
p w.hi

d = Data.define(:x) { include InlBye if ARGV.empty? }.new(x: 3)
p d.bye

n = Struct.new(:x) { include InlBye unless ARGV.empty? }.new(4)
p n.respond_to?(:bye)
begin
  n.bye
rescue NoMethodError => e
  p e.name
end
