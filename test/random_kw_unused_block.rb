# shuffle, shuffle! and sample with `random:` leave a block unused, as the
# calls without the keyword do.
def draws(b)
  a = [3, 1, 2, 5]
  p a.shuffle(random: Random.new(1), &b).sort
  p a.sample(2, random: Random.new(1), &b).size
  p a.include?(a.sample(random: Random.new(1), &b))
  p a.shuffle!(random: Random.new(1), &b).sort
  p a.shuffle(random: Random.new(1)) { raise "run" }.size
  p a.sample(2, random: Random.new(1)) { raise "run" }.size
end
draws(nil)
draws(->(x) { x })
def boxed(t, b) = p(t.shuffle(random: Random.new(1), &b).size, t.sample(1, random: Random.new(1), &b).size)
boxed([1, "a"], nil)
boxed([:b], ->(x) { x })
p [4, 5].shuffle(random: Random.new(3), &:to_s).sum
p [[1, 2, 3].shuffle(random: Random.new(7), &nil), [1, 2, 3].shuffle(random: Random.new(7))].uniq.size
def bad(t, b)
  t.shuffle(random: Random.new(1), &b)
rescue TypeError => e
  puts e.message
end
bad([1, 2], nil)
bad([1, 2], 3)
# a name the run gives, handed on with its keywords and block
def hand(t, n, *a, **k, &b) = t.public_send(n, *a, **k, &b)
p hand([2, 1], :shuffle, random: Random.new(1)).sort, hand([[2, 1]].first, :sample, 2, random: Random.new(1)) { }.size
p hand("ab", :size), hand([3], :sample, random: Random.new(1)) { }
