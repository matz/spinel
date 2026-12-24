# Marshal.load of a Hash subclass whose stores are all of one kind
class HS < Hash; attr_accessor :t; end
class HI < Hash; end
class AI < Array; end
h = HS.new; h["a"] = "b"; h["c"] = "d"; h.t = [1]
z = Marshal.load(Marshal.dump(h)); p z, z.class, z["c"], z.size, z.t
i = HI.new; i[1] = 2; i[300] = 4
z = Marshal.load(Marshal.dump(i)); p z, z.class, z[300]
z[5] = 6; p z.keys, z.sum { |k, v| v }
s = HI.new; p Marshal.load(Marshal.dump(s))
a = AI.new; a << 1 << 2
z = Marshal.load(Marshal.dump(a)); p z, z.class, z.sum
class HY < Hash; end
h = HY.new; 40.times { |i| h[:"k#{i}"] = i }
z = Marshal.load(Marshal.dump([h, h])); p z[0].size, z[0][:k39], z[0].class, z[0].equal?(z[1])
