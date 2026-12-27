# An extend in a loop of the class body (while, until, for, `begin ... end
# while`): the module is mixed in once when the loop body runs once or more,
# and not at all when it never runs
module Counted
  def make = new
end
module M1; def who = :m1; end
module M2; def who = :m2; end

class A
  n = 0
  while n < 1
    n += 1
    extend Counted
  end
end
p A.make.class

class B
  i = 0
  while i < ARGV.size
    extend Counted
    i += 1
  end
end
p B.respond_to?(:make)

class C
  k = 0
  until k >= 2
    k += 1
    extend M1
    extend M2
  end
end
p C.who

class D
  extend M2
  i = 0
  while i < 1
    i += 1
    extend M1
  end
end
p D.who

class E
  while true
    extend M1
    break if ARGV.empty?
    extend M2
    break
  end
end
p E.who

class F
  for x in ARGV
    extend Counted
  end
end
p F.respond_to?(:make)

class G
  begin
    extend Counted
  end while false
end
p G.make.class
