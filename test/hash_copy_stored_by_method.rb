# A method stores keys of other classes into a Hash a call answers from a typed one: a copy (`h.dup`, `h.merge(x)`),
# a part (`h.slice(:a)`) or the Hash itself (`h.itself`). It was refused, or raised TypeError at the store.
module Settings
  def self.defaults = @defaults ||= { a: true, b: nil }

  def self.load(first, second = nil)
    if first && second.nil? && first.is_a?(Hash)
      second = first
      first = nil
    end
    fill(first, defaults.dup, second)
  end

  def self.fill(first, given, options)
    options.each { |k, v| given[k] = v } if options
    [first, given]
  end
end
p Settings.load("s", { "x" => 1, c: true })
p Settings.load({ 5 => :s })
p Settings.load("t")
p Settings.defaults

def fill(given, options)
  options.each { |k, v| given[k] = v } if options
  given
end
OPTIONS = [{ "x" => 1, 5 => :s }, nil]
def opts = @opts ||= { a: true, b: nil }
p fill(opts.dup, OPTIONS[0]), opts
p fill(opts.clone, OPTIONS[0]), opts
p fill(opts.merge({ c: 1 }), OPTIONS[0]), opts
p fill(opts.select { |_, v| v }, OPTIONS[0]), opts
p fill(opts.reject { |_, v| v }, OPTIONS[0]), opts
p fill(opts.compact, OPTIONS[0]), opts
p fill(opts.slice(:a), OPTIONS[0]), opts
p fill(opts.except(:a), OPTIONS[0]), opts
p fill(opts.dup.freeze.dup, OPTIONS[0]), opts
p fill(opts.dup, OPTIONS[1]), opts
p fill({ a: 1 }.transform_values { |v| v + 1 }, OPTIONS[0])
p fill({ "k" => "v" }.dup, OPTIONS[0])
p fill({ 1 => 2 }.itself, OPTIONS[0])

# the Hash answered is the receiver, or keeps what a copy keeps
z = { a: 1 }
p fill(z.merge!({ b: 2 }), OPTIONS[0]).equal?(z), z
w = Hash.new(7)
w[:a] = 1
r = fill(w.dup, OPTIONS[0])
p r[:none], r, w
u = { a: 1 }.compare_by_identity
p fill(u.dup, OPTIONS[0]).compare_by_identity?
f = { a: 1 }.freeze
begin
  fill(f.clone, OPTIONS[0])
rescue FrozenError => e
  p e.class
end
p fill(f.dup, OPTIONS[0]), f
