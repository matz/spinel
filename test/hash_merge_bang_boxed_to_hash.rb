# Hash#merge! / update with an argument read out of a mixed Array that is a
# program object with to_hash: converted through it, as a typed one is; one
# without to_hash, or whose to_hash answers no Hash, is TypeError.
class Either
  def to_hash = { e: 1 }
end
class Plain; end
class Bad
  def to_hash = 5
end
k = { a: 1 }
e = [Either.new, 2.5][0]
p k.merge!(e)
s = { x: 1 }
f = [Either.new, nil][0]
p s.update(f)
[Plain.new, 2.5, nil, Bad.new].each do |v|
  w = [v, 1][0]
  begin
    p({ b: 2 }.merge!(w))
  rescue TypeError => ex
    p ex.message
  end
end
h = { c: 3 }
g = [{ d: 4 }, 1][0]
p h.merge!(g, e)
