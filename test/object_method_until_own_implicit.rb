# A method of Object's answers for a class until the class's own def of the
# name has run, in the calls the language makes as well as the written ones:
# an interpolation, a conversion, a `when`, a pattern, an operator, a block.
class Object
  def to_s = "O"
  def to_str = "O"
  def to_ary = [1, 2]
  def to_a = [1, 2]
  def to_hash = {a: 1}
  def deconstruct_keys(_) = {a: 1}
  def ===(_) = true
  def ==(_) = true
  def -@ = :minus
  def zed = yield(self.class)
end

class Box
  B = new
  TEXT = "#{new}#{B}"
  ADDED = "a" + new
  JOINED = File.join("d", B)
  a, b = new
  PAIR = [a, b]
  WHEN = case 5
         when new then :yes
         else :no
         end
  KEYS = case new
         in {a: 1} then :early
         in {a: 2} then :own
         end
  OPS = [-B, B == 1, B != 1]
  YIELDED = B.zed { |c| [c] }
  BY_PROC = new.zed(&:name)

  def to_s = "own"
  def to_str = "own"
  def to_ary = [3, 4]
  def deconstruct_keys(_) = {a: 2}
  def ===(_) = false
  def ==(_) = false
  def -@ = :own_minus
  def zed = yield(:own)
end

p Box::TEXT, Box::ADDED, Box::JOINED, Box::PAIR, Box::WHEN, Box::KEYS, Box::OPS, Box::YIELDED, Box::BY_PROC
p "#{Box.new}", "a" + Box.new, File.join("d", Box::B)
a, b = Box.new
p a, b
p((case 5 when Box.new then :yes else :no end))
case Box.new
in {a: 1} then p :early
in {a: 2} then p :own
end
p(-Box::B, Box::B == 1, Box::B != 1)
p Box.new.zed { |c| [c] }, Box.new.zed(&:to_s)
