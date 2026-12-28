# A Rational or a Complex among other values runs the method CRuby's lookup
# finds: its class's own ahead of Numeric's, though Object has one of the name
# too, Numeric's own builtin ahead of one a module Numeric includes brings, and
# none that is private in Numeric.
class Object
  def rank = :object
end
module Extra
  def integer? = :extra
  def fresh = :fresh
end
class Numeric
  include Extra
  def rank = :numeric
  def own = :numeric
  private def hidden = :hidden
end
class Rational
  def rank = :rational
end
class Complex
  def own = :complex
end

[5, 3r, 2i, 1.5, 2**70, :a].each do |v|
  p v.rank
  next if v.is_a?(Symbol)
  p v.own, v.integer?, v.fresh, v.send(:hidden)
  begin
    v.hidden
  rescue NoMethodError => e
    puts e.message
  end
end
# ... and a number whose class is known
p 1.5.integer?, 5.integer?, 3r.integer?, 1.5.fresh
