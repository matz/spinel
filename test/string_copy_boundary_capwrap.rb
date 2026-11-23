# A yield into a block that the method wraps in another block or a lambda, with
# the String an ivar, a global or a block parameter.
class Box
  def initialize; @s = +"i"; end
  def once(a) = yield(a)
  def wrap(a, &b) = [1].each { once(a, &b) }
  def lam(a, &b) = ->(x) { once(x, &b) }.call(a)
  def run
    wrap(@s) { |t| t << "w" }
    lam(@s) { |t| t << "l" }
    p @s
  end
end
$g = +"g"
b = Box.new
b.wrap($g) { |t| t << "1" }
b.lam($g) { |t| t << "2" }
p $g
b.run
[+"a"].each { |x| b.wrap(x) { |t| t << "!" }; p x }
