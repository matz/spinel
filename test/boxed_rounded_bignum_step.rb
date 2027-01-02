# spinel: int64
# step with a block on a Bignum that only a rounding makes
v = 1.ceil(-20)
v.step(v) { |x| p x }
v.step(v + 2, 2) { |x| p x }
pr = proc { |x| p [x] }
v.step(v, &pr)
v = -1.floor(-20)
v.step(v - 1, -1) { |x| p x }
v = (9 * 10**18).round(-19)
v.step(v) { |x| p x }
[1, "s", 1e25].each do |r|
  w = r.round(-20)
  w.step(w) { |x| p x }
rescue NoMethodError => e
  puts e.message
end
v = [1e25, "s"][0].truncate
v.step(v) { |x| p x }
