# The module mixed into a builtin comes before the top level, and the last
# one mixed in before the others.
Q = 9
class Unit; def to_s = "top"; end
module M
  Q = 5
  R = 1
  class Unit; def to_s = "unit"; end
  class Boom < StandardError; end
  private_constant :Boom
end
module N; Q = 6; end
module One; TWICE = 1; end
module Two; TWICE = 2; end

class Numeric; include M; include One; include Two; end
class Integer
  P = Q + 1
  class Inner; def q = Q; end
  class << self; def s = Q; end
  def q = Q
  def unit = Unit.new.to_s
  def twice = TWICE
  def pat(x) = case x; when Q then :five; else :no; end
  def dflt(a = Q) = a
  def str = "#{Q}"
  def boom
    raise Boom, "x"
  rescue Boom => e
    "#{e.message} #{e.class}"
  end
end
class Float
  include N
  def q = Q
end
class Rational
  Q = 7
  def q = Q
end
class String
  include N
  def q = size + Q
end
class ArgumentError
  include N
  def q = Q
end

p Integer::P, Integer::Inner.new.q, Integer.s
p 3.q, 3.unit, 3.twice, 3.pat(5), 3.pat(9), 3.dflt, 3.str, 3.boom
p 1.5.q, 3r.q, "ab".q, ArgumentError.new.q, Q

# what a condition skipped brings nothing
LIM = :top
module Late; LIM = :late if ARGV.size > 5; end
module Wide; WIDE = :wide; end
WIDE = :top
class Array
  include Late
  include Wide if ARGV.size > 5
  def lim = LIM
  def wide = WIDE
end
module Enumerable; EACH = :enum if ARGV.size > 5; end
EACH = :top
class Hash; def each_name = EACH; end
p [].lim, [].wide, {}.each_name
