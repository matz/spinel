# An answer of an Enumerable#to_h block that is an object with to_ary is
# converted once, and one whose to_ary is no Array is named.
class Pr
  def initialize(a) = @a = a
  def to_ary = (puts "to_ary"; @a)
end
class W
  include Enumerable
  def each = [1, 2].each { |x| yield x }
end
p W.new.to_h { |x| Pr.new([x, x * 2]) }
begin; W.new.to_h { |x| nil }; rescue TypeError => e; p e.message; end
begin; W.new.to_h { |x| Pr.new(3) }; rescue TypeError => e; p e.message; end
