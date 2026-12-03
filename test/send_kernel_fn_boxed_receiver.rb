# A Kernel function sent to a value read out of a mixed Array runs
# Kernel's function, after the receiver.
def r(v)
  puts "recv #{v.inspect}"
  v
end

p [5, :x][0].send(:Integer, "18")
p [5, :x][1].send(:Integer, "0x1f")
p r([5, "s"][0]).send(:Float, "1.5")
p r([5.0, :x][0]).send(:String, 3)
p r([5, :x][0]).send(:format, "%03d", 7)
p r([nil, 5][1]).send(:sprintf, "%x", 255)
p r([5, :x][1]).send(:Array, nil)
p r([5, :x][0]).send(:Rational, 3)
p r([[1], 5][0]).send(:Integer, "-4")
p [5, :x][0].send(:Integer, "12", 8)
begin
  [5, :x][0].send(:Integer, "zz")
rescue ArgumentError => e
  p e.class
end

