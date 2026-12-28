# `&expr` where expr answers a Symbol that a block gives: the Symbols read off
# the source beside it are not all the value may be.
class Pick
  def call_it(v, &b) = b ? b.call : :swapcase
  def yield_it(v) = block_given? ? yield : :swapcase
  def pass(v, &b) = b ? b.call(v) : :swapcase
  def early(v)
    return :upcase if v == 0
    yield v
  end
  def mixed(v, &b) = v ? b.call : nil
end
pk = Pick.new
def top(v, &b) = b ? b.call : :swapcase

p ["aB"].map(&pk.call_it(1) { :downcase }), ["aB"].map(&pk.call_it(1))
p ["aB"].map(&pk.yield_it(1) { :downcase }), ["aB"].map(&pk.yield_it(1))
p ["aB"].map(&pk.pass(:upcase) { |s| s })
p ["aB"].map(&pk.early(1) { |n| n == 1 ? :downcase : :size }), ["aB"].map(&pk.early(0) { :downcase })
p ["aB"].map(&top(1) { :downcase })
p ["aB"].map(&(ARGV.empty? ? top(1) { :downcase } : :upcase))
p [["aB"].map(&pk.mixed(true) { :length }), ["x"].each(&pk.mixed(true) { proc { |s| s } })]
s = pk.call_it(1) { :downcase }
p ["aB"].map(&s)

maker = -> { :downcase }
p ["aB"].map(&(ARGV.empty? ? maker.call : :upcase)), ["aB"].map(&(ARGV.empty? ? maker.() : :upcase))

h = { a: :upcase }
p ["aB"].map(&h.fetch(:b) { :downcase }), ["aB"].map(&h.fetch(:a) { :downcase })
p ["aB"].map(&h.fetch(:b, :swapcase)), ["aB"].map(&h.delete(:z) { next :size if h; :upcase })
p ["b", "a"].sort_by(&top(1) { :itself }), ["b", ""].reject(&top(1) { :empty? })
begin
  ["aB"].map(&top(1) { :nope })
rescue NoMethodError => e
  p e.message
end
