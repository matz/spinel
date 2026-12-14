# A Float Range with an Integer bound, held in a variable, reads that bound
# back as an Integer; Integer#clamp with a held Float-end range answers it

r = (-Float::INFINITY..5)
p r.begin, r.end, r.min, r.max, r.last, r, r.to_s
begin
  r.first
rescue => e
  p e.class
end

r = (1.5..3)
p r.begin, r.first, r.min, r.end, r.max, r.last, r.minmax, r

def b(x) = (1.5..x)
q = b(3)
p q.end, q.max, q, q.minmax
q = b(3.5)
p q.end, q.max, q.minmax

def b2(x) = (x..3.5)
q = b2(1)
p q.begin, q.min, q.first, q
p (-Float::INFINITY..5).minmax, [(1.5..3), (1..2.5)].map(&:minmax)

r = (-Float::INFINITY...5)
p r.end
begin
  r.max
rescue => e
  p e.class
end

r = (1..2.5)
p 5.clamp(r), 0.clamp(r), 2.clamp(r), 3.clamp(r)
begin
  5.clamp(1...2.5)
rescue ArgumentError => e
  p e.message
end
r = (3..2.5)
begin
  5.clamp(r)
rescue ArgumentError => e
  p e.message
end
r = (1..Float::INFINITY)
p 5.clamp(r), 0.clamp(r)

def cl(x, r) = x.clamp(r)
p cl(5, 1..2.5), cl(5, 1..3), cl(-1, 1..2.5)
rs = [(1..2.5), (0..10)]
p rs.map { |r| 7.clamp(r) }
y = 5.clamp(1..2.5)
p y, y.class
