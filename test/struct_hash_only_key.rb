# A Struct or Data class that defines hash but not eql? was never found
# as a Hash key, and Array#uniq kept both of two equal instances: the
# generated key hooks gave such a class no hash arm (the hash-only arm
# admitted no Struct, and the member-wise arm wants no hash of its own),
# so its keys hashed by address, though its eql? arm compared members.
# The class now hashes by its own hash, as CRuby does, and eql? stays
# member-wise, as Struct#eql? is.
H = Struct.new(:n) do
  def hash; n.hash ^ 7; end
end
h = { H.new(1) => :one, H.new(nil) => :none }
puts [h[H.new(1)], h[H.new(nil)], h[H.new(2)].inspect, h.key?(H.new(1))].join(" ")
puts [H.new(1), H.new(1), H.new(2)].uniq.size
puts [H.new(1).eql?(H.new(1)), H.new(1).eql?(H.new(1.0)), H.new(1) == H.new(1.0)].join(" ")

# the hash is called wherever the key hashes
calls = 0
C = Struct.new(:n) do
  define_method(:hash) { calls += 1; n.hash }
end
g = { C.new(1) => 1 }
g[C.new(1)]
puts calls > 0

# a constant hash still finds only member-equal keys
Z = Struct.new(:a, :b) do
  def hash; 0; end
end
z = { Z.new(1, 2) => :x }
puts [z[Z.new(1, 2)], z[Z.new(2, 1)].inspect].join(" ")

D = Data.define(:n) do
  def hash; n.hash; end
end
d = { D.new(n: 3) => :three }
puts [d[D.new(n: 3)], d[D.new(n: 4)].inspect, [D.new(n: 3), D.new(n: 3)].uniq.size].join(" ")

# a class that is no Struct keeps identity eql? beside its hash
class O
  def hash; 0; end
end
o = O.new
puts [({ o => 1 }[o]), ({ o => 1 }[O.new]).inspect].join(" ")
