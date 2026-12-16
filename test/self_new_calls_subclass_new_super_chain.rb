# The class's `self.new` reached by super from a subclass's `self.new`
# calls `new` on that subclass: the subclass's `self.new` again, whose
# super builds the instance at the bottom.
class A
  def self.new(n)
    n > 0 ? new(n - 1) : super()
  end
end
class B < A
  def self.new(n)
    [:b, super(n)]
  end
end
r = B.new(1)
p r.class, r.size, r[1].class
p r[1][1].class
p A.new(2).class
