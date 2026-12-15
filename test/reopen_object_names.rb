# A Regexp, Rational or Complex reopening of a name Object has leaves Object's own
class Regexp
  def to_s = "RX"
  def inspect = "RXI"
  def hash_re = 11
end
class Rational
  def to_s = "RA"
  def inspect = "RAI"
  def ==(other) = :ra_eq
end
class Complex
  def to_s = "CO"
  def inspect = "COI"
end

o = Object.new
puts o.to_s[0, 9]
puts o.inspect[0, 9]
puts o.hash == o.hash
puts o == o
puts o == Object.new
puts o.eql?(o)
puts o.hash.class

r = /a/
q = 1r
z = Complex(1, 2)
puts r.to_s, r.inspect, r.hash_re
puts q.to_s, q.inspect
puts z.to_s, z.inspect
puts "#{r} #{z}"
puts r
puts z
[r, q, z].each { |v| puts v.to_s, v.inspect }
puts (Class.new { def to_s = "own" }).new.to_s
class Regexp; def only_re = :re; end
puts r.only_re
