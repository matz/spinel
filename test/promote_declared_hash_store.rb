# Under --int-overflow=promote an Integer read from a general Array is boxed,
# as it may be past the machine word. Storing one through a parameter whose
# caller hands it a Hash declared Hash[Integer, Integer] refused the program:
# that Hash cannot be widened. It stays as declared and takes every Integer
# that fits the word, as a value and as a key.
class Ctx
  attr_accessor :resid
end

module Tree
  def self.fill(ctx, hz, n)
    resid = ctx.resid
    j = 0
    while j < n
      hz[j] = resid[j]
      j += 1
    end
  end

  def self.keys(ctx, hz, n)
    resid = ctx.resid
    n.times { |j| hz[resid[j]] = j }
  end

  def self.relay(ctx, n, to:) = both(ctx, to, n)

  def self.both(ctx, hz, n)
    resid = ctx.resid
    n.times { |j| hz[resid[j]] = resid[j] }
  end
end

class Forest
  # @rbs @hr: Hash[Integer, Integer]
  # @rbs @hk: Hash[Integer, Integer]
  # @rbs @hb: Hash[Integer, Integer]

  def initialize(n)
    @n = n
    @hr = {0 => 0}
    @hk = {0 => 0}
    @hb = {0 => 0}
    @pr_buf = Array.new(n, 0)
  end

  def run(ctx, r, v)
    unless ctx.resid.nil?
      Tree.fill(ctx, @hr, @n)
      Tree.keys(ctx, @hk, @n)
      Tree.relay(ctx, @n, to: @hb)
    end
    i = 0
    while i < @n
      @pr_buf[i] = r[i] + v
      i += 1
    end
    ctx.resid = @pr_buf
    [@hr, @hk, @hb]
  end
end

f = Forest.new(3)
c = Ctx.new
r = [1, 2, 3]
f.run(c, r, 2)
p f.run(c, r, 2)

# A Hash nothing declares is widened, and an Array or Hash of Strings still is.
def put(a, v) = a[0] = v
h = {0 => 1}
put(h, 1 << 70)
p h
s = ["x"]
put(s, 1 << 70)
p s

class Values
  attr_reader :values
  def initialize = @values = {"a" => "x"}
  def store = self.values["a"] = 1 << 70
end
v = Values.new
v.store
p v.values

# A Hash of Integers nothing declares takes a value of another kind too.
class Mixed
  def initialize = @h = {0 => 1}
  def run(ctx) = Tree.mix(ctx, h)
  def h = @h
end

module Tree
  def self.mix(ctx, hz)
    hz[1] = ctx.resid[0]
    hz[2] = hz.size > 5 ? ctx.resid[1] : :sym
    hz
  end
end
p Mixed.new.run(c)
