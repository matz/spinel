# The order of the lookup on a Rational and a Complex: the class's own method,
# Numeric's, a module Numeric includes, Object's.
class Object
  def rank = :object
end
module Extra
  def integer? = :extra
  def to_int = :extra
  def clamp(*a) = a
  def extra = [self, :extra]
end
class Numeric
  include Extra
  def rank = :numeric
  private def hidden = 1
end
class Rational
  def rank = :rational
end

r = 3r
c = 2i
p r.rank, c.rank, 5.rank, :a.rank
p 3r.integer?, r.integer?, c.integer?, 3r.to_int, r.extra, c.extra, r.clamp(1, 2)
begin
  c.clamp(1, 2)
rescue NoMethodError
  puts "no clamp"
end
begin
  r.hidden
rescue NoMethodError
  puts "closed"
end
p r.send(:hidden), c.send(:hidden)
