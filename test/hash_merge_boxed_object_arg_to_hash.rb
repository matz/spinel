# merge!, update and merge with an argument read out of a mixed Array:
# a program object in it converts through its #to_hash, as one of a
# single type does.
class Either
  def to_hash = { e: 1 }
end
class Bad
  def to_hash = 5
end
k = { a: 1 }
e = [Either.new, 2.5][0]
p k.merge!(e)
p({ z: 2 }.update(e))
p({ z: 2 }.merge(e))
p({ z: 2 }.merge!(e) { |*a| a })
p((k.merge!([Bad.new, 1][0]) rescue $!.message))
p((k.merge!([3, Bad.new][0]) rescue $!.message))
p((k.merge!([nil, 1][0]) rescue $!.message))
p({ q: 1 }.merge!({ r: 2 }, e))
e = [Either.new, 2.5][0]
h = { 1 => 2, "s" => 3 }
p h.merge!(e)
p h.merge!(e) { |k, a, b| a + b }
g = { 1 => 2, "s" => 3 }
p g.merge(e, { x: 1 })
q = [{ a: 1 }, 3][0]
p q.merge!(e)
p q.merge(e) { |k, a, b| [a, b] }
