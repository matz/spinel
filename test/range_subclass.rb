class R < Range
  def mid = (first + last) / 2
end
class Q < Range
  attr_reader :tag
  def initialize(a, b, tag)
    @tag = tag
    super(a, b)
  end
  def to_s = "Q(#{super})"
end
class N < Range
  def initialize(x); @x = x; end
end
def t
  yield
rescue Exception => e
  p [e.class, e.message]
end
r = R.new(1, 10)
p r, r.to_s, r.inspect, r.class, r.frozen?, r.mid
p r.is_a?(Range), r.kind_of?(R), r.instance_of?(Range), Range === r, R === r, R === (1..2)
p r == (1..10), (1..10) == r, r.eql?(1..10), (1..10).eql?(r), r.hash == (1..10).hash, r.equal?(r)
p r.dup.class, r.clone.class, r.dup.frozen?, r.clone.frozen?, r.dup == r
t { r.send(:initialize, 1, 2) }
p r
f = r.dup.freeze
p f.frozen?, f.clone.frozen?, f.dup.frozen?
t { f.send(:initialize, 1, 2) }
t { f.instance_variable_set(:@a, 1) }
x = R.new(1, 10, true)
p x, x.to_a, x.exclude_end?, x.size, x.count, x.sum, x.min, x.max, x.minmax
p r.each { |i| i }.class, r.each_slice(4).to_a, r.step(3).to_a, r.step(3).class, (r % 3).to_a
p r.include?(5), r.cover?(2..3), r === 4, r.member?(11), r.first(2), r.last(2), r.begin, r.end
p [10, 20, 30, 40][R.new(1, 2)], "hello"[R.new(1, 3)]
srand(1); a = rand(r); p a.between?(1, 10)
p r.map { |i| i * 2 }.class, r.select(&:even?), r.to_a.class, r.entries, r.reverse_each.first(2)
q = Q.new(2, 4, :z)
p q, q.to_s, q.tag, q.to_a, q.inspect, "#{q}", q.class.superclass, Q.ancestors.take(3)
n = N.new(5)
p n, n.frozen?, n.begin, n.end
t { n.to_a }
a = R.allocate
p a, a.class, a.frozen?
a.send(:initialize, 3, 4)
p a, a.frozen?
t { a.send(:initialize, 3, 4) }
s = R.new("a", "e")
p s, s.to_a, s.include?("c"), s.class, s == ("a".."e"), s.mid rescue p $!
fl = R.new(1.0, 2.0)
p fl, fl.include?(1.5), fl.class
t { fl.to_a }
e = R.new(1, nil)
p e, e.first(3), e.end rescue p $!
h = { r => 1 }
p h[1..10], h[r], h[R.new(1, 10)]
p [r, x, q].map(&:class), [r, 1, "s"].map(&:to_s)
case 5 when r then puts "in" end
p r.respond_to?(:mid), r.respond_to?(:each), (1..10).respond_to?(:mid)
p r.instance_variables, q.instance_variables
p Marshal.load(Marshal.dump(r)).class rescue p $!
p r.step(2).map { |v| v }, r.each_with_index.to_a.last, r.to_s.frozen?, r.inspect.frozen?
p R.new(1, 3) <=> 3, r.eql?(r), r != (1..9), r.overlap?(5..20), r.minmax, r.reduce(:+), r.each_entry.to_a.size
