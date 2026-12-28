# A method stores keys of other classes into a new Hash (`h.dup`, `h.merge(x)`, `h.select { }`) whose source the
# program may set in a way no one can follow: a send of a computed name hands `*a` to any writer. The call was refused,
# or, through a boxed parameter, raised TypeError at the store. The new Hash is the callee's alone.
module Settings
  def self.defaults = @defaults ||= { a: true, b: nil }
  def self.defaults=(options)
    @defaults = options
  end

  def self.load(first, options = nil) = fill(first, defaults.dup, options)

  def self.fill(first, given, options)
    options.each { |k, v| given[k] = v } if options
    [first, given]
  end
end

class Forwarder
  def initialize(o) = @o = o
  def method_missing(name, *args, &blk) = @o.__send__(name, *args, &blk)
  def respond_to_missing?(name, all = false) = @o.respond_to?(name, all)
end

class Holder
  attr_accessor :h, :s
  def initialize
    @h = { a: 1, b: 2 }
    @s = { "k" => "v" }
  end
end

EXTRA = { "x" => 1, 5 => :s, c: true }
p Settings.load("s", EXTRA), Settings.load("t"), Settings.defaults
f = Forwarder.new([[1, 2], Settings][ARGV.size])
p f.first
g = Forwarder.new([Settings, 3][ARGV.size])
g.send(:defaults=, { q: 1 })
p Settings.defaults, Settings.load("u", EXTRA), Settings.defaults

def fill(given, options)
  options.each { |k, v| given[k] = v } if options
  given
end

o = Holder.new
p fill(o.h.dup, EXTRA), fill(o.h.clone, EXTRA), fill(o.h.merge({ z: 2 }), EXTRA), fill(o.h.merge, EXTRA)
p fill(o.h.select { |_, v| v == 1 }, EXTRA), fill(o.h.reject { |_, v| v == 1 }, EXTRA)
p fill(o.h.slice(:a), EXTRA), fill(o.h.except(:a), EXTRA), fill(o.h.compact, EXTRA)
p fill(o.h.transform_values { |v| v + 1 }, EXTRA), fill(o.s.dup, EXTRA), fill(o.h.dup, nil)
p fill(ARGV.empty? ? o.h.dup : o.h.merge({ y: 1 }), EXTRA), fill(ARGV.empty? ? o.h.dup : { w: 1 }, EXTRA)
p o.h, o.s

# through a parameter that also takes other values
def put(given, key)
  given = {} if given == 1
  given[key] = :new
  given
end
p put(1, "k"), put([0, 1], 1), put(o.h.dup, "k"), put(o.h.merge({ z: 2 }), 7), put(o.s.dup, :sym)
p put(o.h.select { |_, v| v == 2 }, nil), o.h, o.s

# what the copy keeps
class Kept
  attr_accessor :d, :w, :i, :f, :n
  def initialize
    @d = Hash.new(7)
    @d[:a] = 1
    @w = Hash.new { |_, k| [k, :made] }
    @w[:a] = 1
    @i = { a: 1 }.compare_by_identity
    @f = { a: 1 }.freeze
    @n = { a: 1 }
    @n.instance_variable_set(:@note, "n")
  end
end
k = Kept.new
r = fill(k.d.dup, EXTRA)
p r[:none], r, put(k.d.dup, "k")[:none], k.d
r = fill(k.w.dup, EXTRA)
p r[:none], r.size
r = fill(k.i.dup, EXTRA)
p r.compare_by_identity?, r[+"x"], r[:a], put(k.i.dup, 1).compare_by_identity?
begin
  fill(k.f.clone, EXTRA)
rescue FrozenError => e
  p e.class
end
p fill(k.f.dup, EXTRA), k.f
p fill(k.n.dup, EXTRA).instance_variable_get(:@note), put(k.n.dup, "k").instance_variable_get(:@note)
