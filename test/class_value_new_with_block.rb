# A maker with a literal block of no parameters on a value that may hold a
# builtin class (Thread, Hash, String) takes that builtin's arm.
p [Thread, :x][0].new { 5 }.value
x = 10
p [Thread, 1][0].new { x += 1; x }.value, x
r = [1, 2].map { |i| [Thread, :y][0].new { next i * 3 }.value }
p r
s = [String, 1][0].new("x") { 1 }
p s
class Pt
  def initialize(&b) = @v = b.call
  attr_reader :v
end
p [Pt, 1][0].new { 9 }.v
h = [Hash, 1][0].new { 0 }
p h[:a]
k = [Thread, Pt][ARGV.size]
p k.new { 7 }.value
