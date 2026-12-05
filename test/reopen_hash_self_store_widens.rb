# A store of another kind through self in a method added to Hash widens the
# caller's Hash, as a store through a method's parameter does
class Hash
  def put_s! = self["a"] = "s"
  def put_sym! = self[:k] = 2.5
  def via_put! = put_s!
end

h = { "a" => 1 }
h.put_s!
p h
k = { a: 1 }
k.put_s!
k.put_sym!
p k
w = { "b" => 1 }
w.via_put!
p w
[{ "c" => 1 }].each { |x| x.put_s!; p x }

module PutM
  def put_m! = self["m"] = :v
end
class Hash
  include PutM
end
m = { "a" => 1 }
m.put_m!
p m
