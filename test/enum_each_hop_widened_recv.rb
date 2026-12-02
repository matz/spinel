# `e.each { }` over a local first typed an Enumerator goes through a `to_a`
# hop; a receiver that later widens (a method answering an Enumerator
# without a block and its own object with one, as Matrix.build does) took
# the call to the hop's materialized Array, not what the walk answers
class M
  def initialize(rows) = @rows = rows
  def self.build(r)
    return Enumerator.new { |y| build(r) { |i| y.yield(i) }; :built } unless block_given?
    new(Array.new(r) { |i| yield i })
  end
end
enum = M.build(2)
p enum.class
r = enum.each { 1 }
p r.class
p r == :built || r.instance_of?(M)
p M.build(2) { |i| i * 3 }.instance_variable_get(:@rows)

e = Enumerator.new { |y| y.yield 1; :done }
p e.each { 1 }
