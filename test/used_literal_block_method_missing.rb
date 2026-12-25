# A method_missing that takes a block is given a builtin name's too, where
# its class does not answer the name.
class Relay
  def method_missing(n, *a, &b) = b ? [n, a, b.call] : [n, a]
  def respond_to_missing?(*) = true
end
p Relay.new.take(1) { 77 }, Relay.new.take(1), [3, 4].take(1) { 77 }
p [Relay.new, [5]].map { |o| o.first { 8 } }
