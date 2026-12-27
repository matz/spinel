# Kernel#rand draws below the magnitude of a negative Bignum, as it does for
# an Integer; Random#rand refuses one.
def draws(label, limit)
  x = yield
  p [label, x.is_a?(Integer) && x >= 0 && x < limit]
end
n = ARGV.empty? ? -(2**70) : -(2**71)
draws(:local, 2**70) { rand(n) }
draws(:receiver, 2**70) { Kernel.rand(n) }
draws(:literal, 2**80) { rand(-(2**80)) }
srand(42)
a = rand(n)
srand(42)
p a == rand(2**70)
rand(n)
def bound(k) = rand(k)
p bound(-(2**80)) >= 0, bound(2**80) >= 0
begin
  Random.rand(n)
rescue ArgumentError => e
  puts e.message
end
