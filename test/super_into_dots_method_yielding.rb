# A bare super into `def m(...) = super` passes its arguments with the block

module T1
  class P
    def m(key) = yield(key)
  end
  class A < P
    def m(...) = super
  end
  class B < A
    def m(key) = super
  end
  p B.new.m(3) { |x| x + 1 }
  p A.new.m(3) { |x| x + 1 }
end

module T2
  class P
    def m(key) = block_given? ? yield(key) : key
  end
  class A < P
    def m(...) = super(...)
  end
  class B < A
    def m(key) = super
  end
  class D < B
    def m(key) = super(key) { |x| x * 5 }
  end
  p B.new.m(3) { |x| x + 1 }, B.new.m(4), D.new.m(3)
end

module T3
  class P
    def self.m(key) = yield(key)
  end
  class A < P
    def self.m(...) = super
  end
  class B < A
    def self.m(key) = super
  end
  p B.m(3) { |x| x + 1 }
  module M
    def q(a, b) = yield(a, b)
  end
  class C
    include M
    def q(...) = super
  end
  class D < C
    def q(a, b) = super(b, a)
  end
  p D.new.q(1, 2) { |x, y| [x, y] }
end

module T4
  class P
    def m(a, b = 2, *c) = yield(a, b, c)
  end
  class A < P
    def m(a, ...) = super
  end
  class B < A
    def m(a, b) = super
  end
  class C < A
    def m(a, *r) = super
  end
  class D < A
    def m() = super
  end
  p B.new.m(3, 4) { |*x| x }
  p C.new.m(3, 4, 5) { |*x| x }
  p C.new.m(3) { |*x| x }
  begin; D.new.m { |*x| x }; rescue ArgumentError => e; puts e.message; end
  class Q < P
    def m(...)
      r = super
      [:q, r]
    end
  end
  class R < Q
    def m(a, b = 7)
      r = super { |*x| x.size }
      [r, super]
    end
  end
  p R.new.m(1) { |*x| x }, R.new.m(1, 2) { |*x| x }
end
