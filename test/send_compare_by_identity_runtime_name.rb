# spinel: not-cruby -- CRuby switches the hash to identity keys
# A send of a name the run gives reaches Hash#compare_by_identity, which
# raises NotImplementedError where it runs; the other names answer.
def try
  p yield
rescue NotImplementedError => e
  puts e.class
end
names = [:compare_by_identity, :itself, :size]
names.each { |n| try { {}.__send__(n) } }
h = { a: 1 }
names.each { |n| try { h.public_send(n) } }
p :after
