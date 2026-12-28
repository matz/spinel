# A send of a name the run gives reaches Hash#compare_by_identity, which
# puts the hash in the identity mode as the call written does; the other
# names answer.
def try
  p yield
rescue NotImplementedError => e
  puts e.class
end
names = [:compare_by_identity, :itself, :size]
names.each { |n| try { {}.__send__(n) } }
h = { a: 1 }
names.each { |n| try { h.public_send(n) } }
p h.compare_by_identity?
p({}.__send__([:compare_by_identity, :itself][ARGV.size]))
g = {}.compare_by_identity
k = +"x"
s = g.public_send([:slice, :itself][ARGV.size], k)
p s.compare_by_identity?
p :after
