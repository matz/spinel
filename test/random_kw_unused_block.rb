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
# a block that is no Proc is refused before the count's to_int runs and before
# the generator is asked for a draw
class One
  def to_int
    puts "to_int"
    1
  end
end
def one(n, g, b)
  p [1, 2].sample(n, random: g, &b).size
rescue TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
one(One.new, Random.new(1), 3)
one(One.new, Random.new(1), nil)
one(1, "bad", 3)
one(1, "bad", nil)
def typed(b)
  p [1, 2].sample(One.new, random: Random.new(1), &b).size
rescue TypeError => e
  puts e.message
end
typed(3)
typed(nil)
def mixed(g, b)
  p [1, 2].shuffle(random: g, &b).size
rescue TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
mixed("bad", 3)
mixed("bad", nil)
mixed(Random.new(1), nil)
# the count may be nil (String#index), and the block is still judged first
def found(s, b)
  p [1, 2].sample(s.index("z"), random: Random.new(1), &b).size
rescue TypeError => e
  puts e.message
end
found("a", 3)
found("a", nil)
found("az", 3)
found("az", nil)
