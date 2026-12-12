# A store of another kind through a tap / then block parameter goes into
# the receiver, which widens as a store written on it directly does.
ids = [1, 2].tap { |a| a.push(:sentinel) }
p ids
b = [1, 2].then { |t| t.push(:s); t }
p b
c = [1, 2].tap { |t| t[0] = :s }
p c
h = {a: 1}.tap { |t| t["s"] = 2 }
p h
begin
  {a: 1}.tap { |t| t.merge!("k" => 2) }
  p :merged
rescue NoMethodError => e
  p e.message
end
p({a: 1}.tap { |t| t.merge!("k" => 2) })
p([1, 2].tap { |t| t[1] = "x" })
x = [1.5]
x.tap { |t| t << "y" }
p x
g = {a: 1}
g.tap { }["s"] = 2
p g
def fill(v)
  [v].tap { |r| r << :end }
end
p fill(3)
z = [1, 2].tap { |t| t = [3]; t << :q }
p z
