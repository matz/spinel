# a `<<` or push on a local written a Hash (a literal, Hash.new with a
# default or a block), in code that never runs: no Array evidence, the local
# stays the Hash, and the push that does run is CRuby's NoMethodError. The
# push typed the local a String Array, and the C did not build.
d = Hash.new { |h, k| 0 }
d << "" if ARGV.size > 99
p d[:y]
e = {}
e << 1 if ARGV.size > 99
e[:k] = 2
p e
f = Hash.new(5)
f.push(3) if ARGV.size > 99
p f[1]
begin
  d << ""
rescue NoMethodError => ex
  puts ex.message[0, 24]
end
