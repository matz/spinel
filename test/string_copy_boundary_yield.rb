# A String a global, an ivar or a block parameter hands to a yield, directly
# and through a splat, that the block appends to.
class Box
  def initialize; @s = +"i"; end
  def y(a) = yield(a)
  def ys(*a) = yield(*a)
  def run
    r = y(@s) { |t| t << "!"; t }
    q = ys(@s) { |t| t << "?"; t }
    p [@s, r.equal?(@s), q.equal?(@s)]
  end
end
$g = +"g"
b = Box.new
r = b.y($g) { |t| t << "+"; t }
q = b.ys($g) { |t| t.concat("-"); t }
p [$g, r.equal?($g), q.equal?($g)]
b.run
[+"a", +"b"].each do |x|
  b.ys(x) { |t| t << "." }
  p x
end
