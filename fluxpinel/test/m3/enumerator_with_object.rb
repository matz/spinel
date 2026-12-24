# with_object of an Enumerator over a method of the program, and of one
# whose size is not known
class Pairs
  def initialize(h) = @h = h

  def each_pair
    return to_enum(__callee__) unless block_given?
    @h.each_pair { |k, v| yield [k, v] }
    self
  end
  alias_method :each, :each_pair

  def two
    return to_enum(:two) unless block_given?
    p [:answer, yield(1)]
    p [:answer, yield(2, 3)]
    :done
  end
end
q = Pairs.new({ "a" => 1, "b" => 2 })
p q.each.with_object({}) { |(k, v), h| h.merge!(k.to_sym => v) }
p q.each_pair.with_object([]) { |x, a| a << x }
p q.two.with_object([]) { |x, a| a << x; a.size }
p q.two.each_with_object([]) { |x, a| a << x }
p q.each.with_index(1).with_object([]) { |x, a| a << x }
p q.each.with_object([]) { |x, a| break x }
def early(q) = q.each.with_object([]) { |x, a| return a << x }
p early(q)
p Enumerator.new { |y| y << 1; y.yield 2, 3 }.with_object([]) { |x, a| a << x }
p Enumerator.new { |y| i = 0; loop { y << (i += 1) } }.with_object([]) { |x, a| a << x; break a if x == 3 }
p (1..3).each_slice(2).with_object([]) { |x, a| a << x }
p "ab".each_char.with_object([]) { |x, a| a << x }
p({ a: 1 }.each.with_object([]) { |(k, v), a| a << [k, v] })
p [4, 5].each_with_index.with_object([]) { |(x, i), a| a << x * i }
