# Hash#values_at / #fetch_values on typed hashes. Each key is looked up
# and the values collected into an array; values_at yields what Hash#[]
# does for a missing key (the default, nil unless one is given),
# fetch_values raises KeyError. Results box into a
# poly_array so mixed value types and nil coexist.
h = {a: 1, b: 2, c: 3}
p h.values_at(:a, :c)
p h.values_at(:a, :c, :d)
p h.fetch_values(:a, :b, :c)

s = {"x" => 10, "y" => 20}
p s.values_at("x", "z")

ss = {a: "one", b: "two"}
p ss.values_at(:a, :b, :c)

pp = {a: 1, b: "two", c: nil}
p pp.values_at(:a, :b, :c, :d)

si = Hash.new(2); si["x"] = 1
p si.values_at("x", "z"), si.values_at(:s, nil)
ii = Hash.new(7); ii[1] = 5
p ii.values_at(1, 3), ii.values_at("s"), ii.values_at(nil), ii.values_at(2**70)
st = Hash.new("d"); st["x"] = "v"
p st.values_at("x", "z")
is = Hash.new("q"); is[1] = "w"
p is.values_at(1, 2, :s)
keys = ["x", "y"]
p si.values_at(*keys)
si.default = 9
p si.values_at("z")
sy = Hash.new(4); sy[:a] = 1
p sy.values_at("s")

begin
  h.fetch_values(:a, :z)
rescue KeyError
  puts "KeyError raised"
end
