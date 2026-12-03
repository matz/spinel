# One method handed an Array subclass that answers an iterator itself (with
# or without a super into Array), a plain Array and a subclass that leaves
# the name to Array, called with a real proc: each runs its own method,
# and the Arrays run the proc as a block. The subclass's method is called
# through its proc form, which the dispatch names.
class Sub < Array
  def map!(*a, &blk) = super(*a, &blk)
end
class Sub2 < Array
  def map!(&blk) = [:sub2, super(&blk)]
  def rindex(*a, &blk) = [:sub2, a.size]
end
class Plain < Array
end
def f(v, pr) = v.map!(&pr)
def g(v) = v.map! { |x| x + 1 }
def h(v, pr) = v.rindex(&pr)
def u(v, pr) = v.uniq(&pr)
pr = proc { |x| x * 2 }
p f(Sub.new([1, 2]), pr)
p f(Sub2.new([1, 2]), pr)
p f(Plain.new([5]), pr)
p f([3, 4], pr)
p g(Sub.new([1, 2]))
p g(Sub2.new([1, 2]))
p g([3, 4])
three = proc { |x| x == 3 }
p h(Sub2.new([3]), three)
p h(Plain.new([3, 1, 3]), three)
p h([1, 3, 2], three)
half = proc { |x| x % 2 }
p u(Plain.new([1, 2, 3]), half)
p u([4, 6, 7], half)
