# A method that returns `call(o).to_a` hands back the Array itself, as
# Array#to_a answers self, when o is an Array of any representation.
def id(v) = v
def wrap(o, k)
  case k
  when 62 then id(o).to_a
  end
end
def plain(o) = id(o).to_a
a = [1, 2]
p wrap(a, 62).equal?(a), wrap(a, 63).equal?(a), wrap(3, 0)
p plain(a).equal?(a), plain(1..3), plain(["x", :y]).size
s = ["a", "b"]
p plain(s).equal?(s)
