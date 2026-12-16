# Each arm of the switch a bare `new` in `self.new` takes on the receiving
# class binds its arguments in the arm: a subclass's `self.new` the call
# cannot take raises only where self is that subclass. A subclass's
# yielding `self.new` takes the call's block.
class A
  def self.new(n)
    n > 0 ? new(n - 1) : :ok
  end
end
class B < A
  def self.new(n, extra)
    super(n)
  end
end
p A.new(1)
begin
  B.new(1, :x)
rescue ArgumentError => e
  p e.class
end

class P
  def self.new(n, &b)
    n > 0 ? new(n - 1, &b) : 0
  end
end
class Q < P
  def self.new(n)
    n > 0 ? super(n) : yield
  end
end
p Q.new(1) { 42 }
p P.new(2) { 7 }

# The class's own `self.new` may yield too: its `new` still reaches the
# receiving class's `self.new`, and the block it forwards reaches the yield.
class Y
  def self.new(n, &b)
    n > 0 ? new(n - 1, &b) : yield
  end
end
class Z < Y
  def self.new(n, &b)
    n > 0 ? super(n, &b) : 42
  end
end
p Z.new(1) { 7 }
p Y.new(2) { 7 }

module YM
  def self.new(n)
    n > 0 ? [new(n - 1) { |x| x }] : yield(:leaf)
  end
end
p YM.new(1) { |x| x }

# Each arm's value fills the slot the arms join to: an Integer beside a
# Bignum widens, an object of a subclass takes the slot's class.
class N
  def self.new(n)
    n > 0 ? new(n - 1) : 1000000000000000000000000000000
  end
end
class O < N
  def self.new(n)
    p super(n) if n > 0
    7
  end
end
O.new(1)
p N.new(1)

class S
  def self.new(n)
    n > 0 ? new(n - 1) : allocate
  end
  def tag = :s
end
class T < S
  def self.new(n)
    super(n) if n > 0
    allocate
  end
  def tag = :t
end
p T.new(1).tag
p S.new(1).tag
