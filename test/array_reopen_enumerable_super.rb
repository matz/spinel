# A reopened Array's first, take or drop calls super: CRuby's is
# Enumerable's, which answers an Array as Array's own method does.
class Array
  def first(*a)
    r = super
    r.nil? ? :none : r
  end

  def take(n)
    super(n + 1)
  end

  def drop(n)
    super(n).reverse
  end
end

p [].first, [3, 4].first, [3, 4].first(1)
p [1, 2, 3].take(1)
p [1, 2, 3, 4].drop(1)
