# tally, grep and grep_v taken as a Method of a builtin that has them from
# Enumerable: an Array, a Hash, a Range, an Enumerator, and a value of any of
# these.
p [1, 2, 2].method(:tally).call
p [1, 2, 2].method(:tally).call({ 1 => 5 })
p [1, 2, 2].method(:grep).call(2)
p [1, 2, 2].method(:grep).call(2) { |x| x * 3 }
p [1, nil, 2].method(:grep_v).call(nil)
p (1..3).method(:tally).call
p (1..3).method(:grep).call(2..3)
p (1..3).method(:grep_v).call(2..3) { |x| -x }
p({ a: 1 }.method(:tally).call)
p({ a: 1 }.method(:grep).call(Array))

e = [1, 2, 2].each
p e.method(:tally).call
p e.method(:grep).call(2)
p e.method(:grep_v).call(2)
p %w[a b a].each_slice(2).method(:tally).call

words = %w[a b ab].method(:grep)
p words.call(/a/)
p words.call(/b/, &:upcase)
p words.owner, words.arity
t = [1, 1].method(:tally)
p t.owner, t.arity, t.name, t.receiver
p [Integer, 5].map(&[1, 2].method(:grep))

def tally_of(v) = v.method(:tally)
p tally_of([1, 1]).call
p tally_of("a".."b").call
p tally_of({ a: 2 }).call
begin
  tally_of(3)
rescue NameError => err
  puts err.message
end

begin
  [1].method(:grep).call
rescue ArgumentError => err
  puts err.message
end
p Array.instance_method(:tally).bind([1, 1]).call
