# Rational, Complex, Regexp or Proc and Object both define a name: Object's
# method holds the class's as a branch, and any other builtin that has the
# method keeps its own.
class Rational
  def to_i = 9
  def round(n = 0) = 90 + n
  def zero? = :rational
  def nil? = :rational
end
class Complex
  def abs = 9
  def zero? = :complex
end
class Integer; def abs = 8; end
class Regexp
  def source = "r"
  def match?(o) = :regexp
end
class Proc; def arity = 9; end
class Object
  def to_i = 4
  def round(n = 0) = 40 + n
  def zero? = :object
  def abs = 4
  def source = "o"
  def match?(o) = :object
  def arity = 4
  def nil? = :object
end
class K; def to_i = 3; end

p [1, 1.5, "7", 3r, :a, nil, K.new].map { |v| v.to_i }
def int(v) = v.to_i
p int(3r), int(2.5), int(:a)
p [7r / 2, 1, 2.5, "s"].map { |v| v.round }
p [7r / 2, 1, 2.55, "s"].map { |v| v.round(1) }
p [3r, 1, 2i, "7", 0.0].map { |v| v.zero? }
p [3i, -1, -1.5, "s"].map { |v| v.abs }
p [/a/, 1, "s"].map { |v| v.source }
p [/a/, :a, "s", 5].map { |v| v.match?("a") }
p [proc { |a| a }, 1, "s"].map { |v| v.arity }
p [3r, 1, nil].map { |v| v.nil? }

# the text of a value: the class's def for its own, Object's for what has none
class Rational; def to_s = "r"; end
class Regexp; def inspect = "x"; end
class Object
  def to_s = "o"
  def inspect = "i"
end
puts 3r, 1, "s", Object.new
p 3r.to_i, 3r.round(2), 3r.zero?, 2i.abs, 3r.to_s, 2i.to_s, /a/.source
puts "#{3r} #{1} #{Object.new}"
[3r, 1, Object.new].each { |v| puts v, "#{v}" }
p(/a/, 1, Object.new, [/a/, 2i])
puts [3r, Object.new, 1].join(",")
