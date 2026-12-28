# spinel: reject-lazy: a lazy chain held in an instance, class or global variable or a constant
# A program with a `lazy` of its own keeps the refusal of a chain no loop
# takes in: which of the two a call means is the run's to know.
class Flag
  attr_accessor :lazy
end
f = Flag.new
f.lazy = true
p f.lazy
$l = [1, 2, 3].lazy
p $l.map { |x| x + 1 }.to_a
