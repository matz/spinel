# A splat handed to the `new` of a Data class whose initialize takes keywords:
# each value goes to the keyword of the member it lands on, and the count is
# judged as the program runs.
def err
  yield
rescue ArgumentError => e
  puts e.message
end

Span = Data.define(:first, :last) do
  def self.of(s) = new(*s.split("-").map(&:to_i))
  def self.pair(a) = self.new(0, *a)
  def initialize(first:, last: first) = super
  def moved(*by) = self.class.new(first + by.sum, *[last])
end
a = [3, 9]
p Span.new(*a), Span[*a], Span.of("3-9"), Span.of("3")
p Span.pair([5]), Span.pair([]), Span.new(*[1], *[2]), Span.new(*a.first(1), 7)
p Span.of("1-2").moved(1, 1)
p [[1, 2], [3]].map { |x| Span.new(*x) }
err { Span.new(*[1, 2, 3]) }
err { Span.new(1, 2, *a) }
err { Span.new(*[]) }

class Named < Data.define(:name, :size)
  def initialize(name:, size: nil)
    raise ArgumentError, "no name" if name.empty?
    super(name: name.to_s, size: size || name.size)
  end
end
class Sub < Named; end
p Named.new(*["ab", 7]), Named.new(*["abc"]), Sub.new(*["x"]), Named[*%w[q]]
err { Named.new(*[""]) }
err { Sub.new(*["x", 1, 2]) }

# an initialize that takes any keyword
Opt = Data.define(:a, :b) do
  def initialize(**kw) = super(**{ b: 0 }.merge(kw))
end
p Opt.new(*[1, 2]), Opt.new(*[3])
err { Opt.new(*[1, 2, 3]) }

# the values are read once, in order, and a Hash among them is a value
log = []
v = ->(x) { log << x; x }
p Span.new(v.(1), *[v.(2)]), log
p Span.new(*[{ first: 1 }]).first
k = Span
p k.new(*a)

# one made while another's values are read
p Span.new(*[Span.new(*[1]).last, Span.new(*[4, 5]).last])

# no initialize of its own: as before
Plain = Data.define(:x, :y)
p Plain.new(*a)
err { Plain.new(*[1]) }
err { Plain.new(*[1, 2, 3]) }

# a class named by a path, and a private `new`, refused whatever the count
module Outer
  Point = Data.define(:x) do
    def initialize(x: 0) = super
  end
end
p Outer::Point.new(*[3]), ::Outer::Point.new(*[4])

Hidden = Data.define(:x, :y) do
  private_class_method :new
  def self.make(*a) = new(*a)
  def initialize(x: 0, y: 1) = super
end
[[1], [1, 2, 3]].each do |a|
  Hidden.new(*a)
rescue NoMethodError => e
  puts e.message
end
p Hidden.make(5), Hidden.make(5, 6)
# (`[]` is public still)
p Hidden[*[1]], Hidden[*[1, 2]], Hidden[7]
begin
  Hidden[*[1, 2, 3]]
rescue ArgumentError => e
  puts e.message
end
