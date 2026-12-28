# A lazy chain over a Float Range raises where it is walked, held in a local, in place or boxed.
def t
  p yield
rescue TypeError => e
  puts e.message
end
f = (1.5..3.0)
t { f.lazy.map { |x| x }.to_a }
t { f.lazy.map { |x| x }.first(1) }
t { f.lazy.select { |x| x }.first }
t { (1.5..3.0).lazy.map { |x| x }.to_a }
t { f.lazy.to_a }
t { f.to_a }
t { f.map { |x| x } }
t { f.each_slice(2).to_a }
g = (1.5..)
t { g.lazy.map { |x| x }.first(1) }
def m(r) = r.lazy.map { |x| x }.first(2)
t { m(1.5..2.5) }
t { m(1..2.5) }
f = (1.5..3.0)
y = f.lazy.map { |x| x }
begin
p y.to_a
rescue TypeError => e
puts e.message
end
z = (1.5..3.0).lazy.map { |x| x }
begin
p z.first(1)
rescue TypeError => e
puts e.message
end
hi = [3.5].first
w = (1..hi)
p w.lazy.map { |x| x }.to_a
yy = w.lazy.map { |x| x }
p yy.to_a
i = (1..[Float::INFINITY].first)
p i.lazy.map { |x| x * 2 }.first(2)
j = i.lazy.map { |x| x * 2 }
p j.first(2)
def lo = (puts "lo"; 2)
v = (lo..4.5).lazy.map { |x| x + 1 }
puts "held"
p v.to_a, v.first
