# The super_method of a method the class defines itself, with an include of
# the name behind it that may not have run, or that a reopening runs.
module N
  def two(x) = [:N, x]
end
class B
  def two(x) = [:B, x]
end
YES = ARGV.empty?
NO = ARGV.size > 5

class Q1 < B; def two(x) = [:Q, x]; include N if YES; end
m = Q1.new.method(:two)
p m.owner, m.call(1), m.super_method.owner, m.super_method.call(2)
class Q2 < B; def two(x) = [:Q, x]; include N if NO; end
m2 = Q2.new.method(:two)
p m2.owner, m2.call(1), m2.super_method.owner, m2.super_method.call(2)

class Q3 < B; def two(x) = [:Q, x]; end
class Q3; include N; end
m3 = Q3.new.method(:two)
p m3.owner, m3.super_method.owner, m3.super_method.call(3)

# from a class below, which includes the module as well
class C1 < Q1; include N; end
m4 = C1.new.method(:two)
p m4.owner, m4.super_method.owner, m4.super_method.call(4)

# with nothing behind the include
class Q5; def two(x) = [:Q, x]; include N if YES; end
class Q6; def two(x) = [:Q, x]; include N if NO; end
p Q5.new.method(:two).super_method.owner, Q6.new.method(:two).super_method
p Q5.new.two(5), Q6.new.two(6)

# one variable for Methods of two classes, and boxed receivers
m = Q2.new.method(:two)
p m.super_method.owner, m.super_method.call(7)
m = Q1.new.method(:two)
p m.super_method.owner, m.super_method.super_method.owner
[Q1.new, Q2.new].each do |o|
  s = o.method(:two).super_method
  p s.call(8), s.super_method.nil?
end
