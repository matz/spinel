# A block handed on to a Hash's zip takes each row, and so does one on a receiver only the run time knows, in a program
# with a zip of its own.
def fwd(o, &b) = o.zip([9], &b)

p(fwd({ a: 2, b: 1 }) { |x| p x })
p(fwd({ a: 2, b: 1 }) { |x, y| p [x, y] })
p(fwd({ a: 2 }) { |(k, v), y| p [k, v, y] })
p(fwd({ a: 2 }) { |*x| p x })
p(fwd({ a: 2, b: 1 }) { |x| break x })
p fwd({ a: 2, b: 1 })
def fwd_anon(o, &) = o.zip([9], &)
p(fwd_anon({ "k" => 1.5 }) { |x| p x })

class Pairs < Hash
  def walk(x, &b) = self.zip(x, &b)
end
class OwnPairs < Pairs
  def zip(*a)
    yield 1, 2 if block_given?
    [:own, a.size]
  end
end
s = Pairs.new
s[:a] = 1
s[:b] = 2
p(s.walk([5]) { |x| p x })
p(s.walk([5]) { |(k, v), y| p [k, v, y] })
p s.walk([5])
p(OwnPairs.new.walk([5]) { |x, y| p [x, y] })

[OwnPairs.new, [5, 6], { a: 1 }, (1..2)].each do |v|
  p(v.zip([9]) { |x| p x })
  p(v.zip([9]) { |*x| p x })
  p(v.zip([9]) { |x, y = 5| p [x, y] })
  p(v.zip([9]) { |x, *r| p [x, r] })
  p(v.zip([9], [8, 7]) { |x| p x })
  p(v.zip([9], [8, 7]) { |x, y, z| p [x, y, z] })
end
