class Range
  def width = self.end - self.begin
end
class R < Range
  def mid = (first + last) / 2
  def each_even
    each { |i| yield i if i.even? }
  end
end
class RR < R
  attr_accessor :label
  def initialize(a, b, label = "none")
    super(a, b)
    @label = label
  end
  def inspect = "#<RR #{label} #{super}>"
end
def t
  yield
rescue Exception => e
  p [e.class, e.message]
end
def span(rg) = rg.last - rg.first
r = R.new(1, 10)
rr = RR.new(3, 6, "x")
p r.width, rr.width, rr.mid, rr.label, rr
p rr == RR.new(3, 6), rr == (3..6), (3..6) == rr, rr.eql?(RR.new(3, 6))
p rr.class, rr.class.superclass, rr.is_a?(R), rr.is_a?(Range), RR.ancestors.include?(Enumerable)
p span(r), span(rr), span(2..5)
acc = []
r.each_even { |i| acc << i }
p acc
p [*r].size, Array(rr), [*rr], r.sum, rr.to_a.reverse, r.each_with_object([]) { |i, a| a << i * i }.last
for i in rr do print i, " " end
puts
p "#{r} #{rr}", r.to_s, rr.to_s, r.inspect
case rr
when RR then puts "RR"
end
case r
when Range then puts "Range"
end
case rr
in R => q then p q.class
end
s = Marshal.dump(rr)
p s.bytes.size, Marshal.load(s).class, Marshal.load(s).label, Marshal.load(s).to_a
p Marshal.dump(r) == "\x04\bo:\x06R\b:\texclF:\nbegini\x06:\bendi\x0F".b
p Marshal.load(Marshal.dump(R.new("a", "c"))).to_a, Marshal.load(Marshal.dump(R.new(1.5, 2.5, true)))
d = rr.dup
d.label = "y"
p d, rr, d.frozen?, rr.frozen?
rr.freeze
p rr.frozen?, rr.dup.frozen?, rr.clone.frozen?
t { rr.label = "z" }
p [r, rr, 1..2].map { |x| x.size }, [rr, r].map(&:mid), [r, rr].include?(1..10)
p r.hash == (1..10).hash, { r => 1 }.key?(1..10), [r, 1..10].uniq.size
p r.min, r.max, r.minmax, r.count, r.to_a.sample.class, r.entries.size, r.tally.size, r.each_cons(9).to_a
p r.each_slice(3).map(&:sum), r.find { |v| v > 4 }, r.partition(&:odd?)
p R.new(1, 5).step(2).to_a, R.new(1.0, 2.0).step(0.5).to_a, R.new("a", "e").step(2).to_a
p (r.frozen? ? 1 : 0), r.equal?(r), r.equal?(r.dup), r.object_id == r.object_id
k = Class.new(Range) { def twice = to_a * 2 }
p k.new(1, 2).twice, k.new(1, 2).class.superclass
p r.respond_to?(:width), R.instance_methods(false).sort
p r.then { |v| v.class }, r.tap { |v| v }.class, r.itself.class, r.instance_of?(R), r.frozen?
