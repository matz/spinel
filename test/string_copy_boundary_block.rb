# A String a global, an ivar and a class variable hold is the String itself
# inside a lambda, a proc and a Method that appends to it.
class Box
  @@c = +"c"
  def initialize; @s = +"i"; end
  def run
    add = ->(t) { t << "!"; t }
    r = add.call(@s)
    q = add.call(@@c)
    p [@s, r.equal?(@s), @@c, q.equal?(@@c)]
  end
end
$g = +"g"
add = proc { |t| t << "?" }
r = add.call($g)
p [$g, r.equal?($g)]
Box.new.run
