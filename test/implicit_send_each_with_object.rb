# A receiverless send of each_with_object walks the class by its #each.
class M
  include Enumerable
  def each
    yield 1
    yield 2
  end
  def f(n) = __send__(:each_with_object, [n]) { |v, m| m << v }
end
p M.new.f(1)
