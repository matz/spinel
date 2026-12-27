# A Method of a builtin's method on a value held boxed (an Enumerator a method answers
# beside its block's value) binds the value through the builtin's wrapper.
class Day
  def walk(k)
    return to_enum(:walk, k) unless block_given?
    yield k
  end
  def none(k)
    return to_enum(:none, k) unless block_given?
  end
end
e = Day.new.walk(5)
p e.map { |x| x }
p e.method(:map).call { |x| x + 1 }
p Day.new.none(5).method(:map).call(&:n)
p Day.new.walk(3).method(:to_a).call
