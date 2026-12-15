# A method_missing that sends on the name it was handed reaches every method
# of the wrapped object once a caller hands it a name the run computes.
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

h = Hand.new(Wide.new(13))
p h.alpha(1)
# a name the run computes reaches every method
calc = ["unused", "one"].join("_")
p h.send(calc)
p h.public_send("unused_" + "two", 4)
which = ["gam", "ma"].join
p h.send(which)
p h.respond_to?(calc)
begin
  h.send(["hid", "den"].join)
rescue NoMethodError => e
  p [e.class, e.name]
end
