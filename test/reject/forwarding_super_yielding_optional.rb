# (`each` is a builtin's name too, and an anonymous module's super is not
# followed: with any other name, or in a class, this builds)
class B
  prepend(Module.new { def each(...) = super(...) })
  def each(a, b = 3) = yield(a + b)
end
p B.new.each(1) { |x| x * 2 }
p B.new.each(1, 5) { |x| x * 2 }
