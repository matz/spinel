# A method_missing that sends the name it was handed on to a wrapped object
# (a Delegator, or one written by hand) answers for every name a caller can
# hand it, while the wrapped class's methods no caller names stay unused.
require "delegate"

class Wide
  def initialize(n) = @n = n
  def alpha(x) = x + @n
  def beta(x, y = 1) = x * y + @n
  def gamma = "gamma#{@n}"
  def delta(*a, k: 0, &b) = b ? b.call(a.sum + k) : a.sum + k + @n
  def +(o) = Wide.new(@n + o)
  def ==(o) = o.is_a?(Wide) && o.n == @n
  def [](i) = @n * i
  def to_s = "Wide(#{@n})"
  def each
    yield @n
    yield @n + 1
  end
  def n = @n
  def unused_one = :one
  def unused_two(a) = [:two, a]
  def spelled_only = :spelled
  private def hidden = :hidden
end

class Hand
  def initialize(o) = @o = o
  def method_missing(m, *args, **kw, &blk)
    if @o.respond_to?(m)
      @o.__send__(m, *args, **kw, &blk)
    else
      super
    end
  end
  def respond_to_missing?(m, priv = false) = @o.respond_to?(m, priv)
end

# a Symbol the program spells is no call: its method is not run
TABLE = { spelled_only: 1, unused_one: 2 }
p TABLE.keys

def show(tag, d)
  p [tag, d.alpha(1), d.beta(2), d.beta(2, 3), d.gamma]
  p [tag, d.delta(1, 2), d.delta(1, k: 5), d.delta(1, 2) { |v| v * 10 }]
  p [tag, (d + 4).n, d[3], d.n]
  p [tag, d.send(:alpha, 10), d.public_send(:gamma), d.__send__(:beta, 4, 5)]
  p [tag, d.respond_to?(:alpha), d.respond_to?(:nope), d.respond_to?(:hidden)]
  r = []
  d.each { |v| r << v }
  p [tag, r]
  p [tag, [1, 2].map { |v| d.alpha(v) }]
  begin
    d.nope(1)
  rescue NoMethodError => e
    p [tag, e.class, e.name]
  end
  begin
    d.hidden
  rescue NoMethodError => e
    p [tag, e.class, e.name]
  end
end

show(:simple, SimpleDelegator.new(Wide.new(1)))
show(:hand, Hand.new(Wide.new(2)))
show(:nested, Hand.new(SimpleDelegator.new(Wide.new(3))))

# a name held in a variable, and one a list gives
d = SimpleDelegator.new(Wide.new(5))
name = ARGV.empty? ? :beta : :alpha
p d.send(name, 2)
%i[alpha beta].each { |m| p d.public_send(m, 7) }
p [:gamma].map { |m| Hand.new(Wide.new(6)).send(m) }

# a value that is a delegator or not
mixed = [Wide.new(7), SimpleDelegator.new(Wide.new(8)), Hand.new(Wide.new(9))]
p mixed.map { |o| o.alpha(1) }
p mixed.map { |o| o.gamma }
p mixed.map(&:n)

# the text conversions a caller makes
puts SimpleDelegator.new(Wide.new(10)).to_s
puts "#{SimpleDelegator.new(Wide.new(11))}"
p SimpleDelegator.new(Wide.new(12)) == Wide.new(12)
