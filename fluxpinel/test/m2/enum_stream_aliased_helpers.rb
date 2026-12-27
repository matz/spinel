# an alias of another builtin in place of an Array method is not the builtin
class Array
  alias << unshift
end
class E
  include Enumerable
  def each
    yield 1
    yield 2
    self
  end
end
p E.new.map { |x| x }
p E.new.select { |x| true }
p E.new.sort_by { |x| x }
