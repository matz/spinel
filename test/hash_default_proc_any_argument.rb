# the Proc Hash#default_proc answers takes any first argument
h = Hash.new { |x, k| [x.size, k] }
p h.default_proc.call({a: 1}, 5), h.default_proc.call({"a" => 1, 2 => 3}, 5), h[1]
h = Hash.new { |x, k| x[k] = k * 2 }
g = {}
p h.default_proc.call(g, 5), g, h, h[4], h
pr = h.default_proc
p pr.call({}, 3), pr.({}, 4), pr[{}, 5], pr.yield({}, 6), h
h = Hash.new { |x, k| x.class }
p h.default_proc.call(3, 5), h.default_proc.call(nil, 5), h.default_proc.call([1], 5), h[0]
h = Hash.new { |x| x.size }
p h.default_proc.call({a: 1}), h[3], h.default_proc.arity, h.default_proc.lambda?
h = Hash.new(capacity: 10) { |x, k| k.to_s }
p h[:a], h.default_proc.call(nil, 5), h
h = Hash.new { 7 }
p h[1], h.default_proc.call, h.default_proc.equal?(h.default_proc)
h.default = 3
p h.default_proc, h[1]
def mk(v) = Hash.new { |x, k| x[k] = v + k }
a, b = mk(1), mk(2)
p a[1], b[1], a.default_proc.call({}, 3), a, b
hs = 3.times.map { |i| Hash.new { |x, k| x[k] = k * i } }
p hs.map { |x| x[5] }, hs.map { |x| x.default_proc.call({}, 7) }, hs
h = Hash.new { |x, k| x[k] = Hash.new { |y, l| y[l] = k + l } }
p h[1][2], h, h[1].default_proc.call({}, 9)
begin
  Hash.new(3) { |x, k| k }.default_proc
rescue ArgumentError => e
  puts e.message
end
