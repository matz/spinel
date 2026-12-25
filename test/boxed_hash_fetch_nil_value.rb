# fetch on a boxed receiver that is an Integer-valued Hash a store of nil
# through a method parameter marked: the nil value is read as nil
def put(h, k, v)
  h[k] = v
end
x = { "a" => 1, "b" => 2 }
put(x, "n", nil)
put(x, "c", 3)
b = [x, 1].first
p b.fetch("n")
p b.fetch("c")
p b.fetch("n", 7)
p b.fetch("z", 7)
begin
  b.fetch("z")
rescue KeyError => e
  p e.message
end
p b
