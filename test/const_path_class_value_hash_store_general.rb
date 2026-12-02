# A store into `m::H` with m a class or module known only at run time
# (`[]=`, `store`, `merge!`, `update`) stores into whichever class's H m
# holds: each Hash constant the path can read takes the key and value as
# its own store's do, beside the typed Arrays a push or an element store
# through such a path widens.
module RegA
  H = {"a" => 1}
  S = {a: "x"}
end
module OtherA
  H = {"b" => 2}
  S = {b: "y"}
end
[RegA, OtherA].each { |m| m::H[:k] = "v" }
p RegA::H, OtherA::H
m = [RegA, OtherA][1]
m::S.store("s", 3)
p RegA::S, OtherA::S
m::H.merge!({1 => 2.5})
m::S.update({nil => :z})
p OtherA::H, OtherA::S

module RegB
  H = {"a" => 1}
  E = {}
  T = [+"t"]
end
module OtherB
  H = {b: "x"}
  E = {}
  T = {0 => 1.5}
end
def put(m, k, v) = m::H[k] = v
put(RegB, "c", 3)
put(OtherB, :d, "y")
p RegB::H, OtherB::H
[RegB, OtherB].each { |m| m::E["k"] = 1 }
p RegB::E, OtherB::E, RegB::E["k"] + OtherB::E["k"]
[RegB, OtherB].each { |m| m::T[0] = :z }
p RegB::T, OtherB::T
m = [RegB, OtherB][0]
m::H.update({:q => nil})
m::H.store(2, [1])
p RegB::H, OtherB::H
