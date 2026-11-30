# A rescue around a yield is kept when a super reaches the method with no
# block, or with a block that raises, or `new` reaches an initialize with no
# block, while another call site passes a literal block that cannot raise.
# A block whose parameters splat the yielded value through a raising to_ary
# keeps the rescue too.

class A
  def f
    begin
      yield
    rescue LocalJumpError
      2
    end
  end

  def g
    begin
      yield
    rescue RuntimeError => e
      e.message
    end
  end
end

class B < A
  def f
    super
  end

  def g
    super { raise "boom" }
  end
end

class C < A
  def f(&b) = super
end

p A.new.f { 1 }
p((B.new.f rescue $!.class))
p((C.new.f rescue $!.class))
p((B.new.f { 5 } rescue $!.class))
p A.new.g { 3 }
p((B.new.g rescue $!.class))

class D
  attr_reader :v

  def initialize
    @v = begin
      yield
    rescue LocalJumpError
      4
    end
  end
end

class E < D
  def initialize
    super { 6 }
  end
end

p E.new.v
p((D.new.v rescue $!.class))

class F
  def f(x)
    begin
      yield x
    rescue RuntimeError
      7
    end
  end
end

class G < F
  def f(x)
    super { |a, b| 8 }
  end
end

class X
  def to_ary = raise "boom"
end

p G.new.f(X.new)
p F.new.f(X.new) { |a, b| 9 }
p F.new.f(X.new) { _1.to_s + _2.to_s }
p F.new.f([1, 2]) { _1 + _2 }
