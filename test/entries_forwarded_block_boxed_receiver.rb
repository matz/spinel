# Enumerable#entries runs no block, so a forwarded &b on a receiver that
# may be an Array or a Hash answers the elements as without one, for an
# Array as much as for a Hash, also through a send forwarder
def ent(o, &b) = o.entries(&b)
def snd(o, n, &b) = o.__send__(n, &b)
def fwd(o, n, *a, &b) = o.__send__(n, *a, &b)

p ent([3, 1, 2]), ent({a: 1}), ent([1]) { |x| x * 10 }
p snd([3, 1, 2], :entries), snd({b: 2}, :entries)
p fwd([3, 1, 2], :entries), fwd({c: 3}, :entries), fwd(4..6, :entries)
x = [[7, 8], {d: 4}][ARGV.size]
p x.entries { |v| v }
begin
  ent(nil)
rescue NoMethodError => e
  p e.message
end
