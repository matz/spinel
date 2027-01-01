# A def that replaces an accessor keeps its own name when an alias names it

module T1
  class Stack
    def initialize = @size = 4
    attr_reader :size
    def size = @size * 10
    alias length size
  end
  p Stack.new.size
  p Stack.new.length
end

module T2
  class Stack
    def initialize = @size = 4
    attr_reader :size
    def size = @size * 10
    alias_method :length, :size
    attr_writer :cap
    def cap=(v); @cap = v * 2; end
    alias setcap cap=
    def cap = @cap
  end
  s = Stack.new
  p s.size, s.length
  s.cap = 3
  p s.cap
  s.setcap(5)
  p s.cap
end

module T3
  class A
    def initialize = @size = 4
    attr_reader :size
    alias old size
    def size = old * 10
    alias length size
  end
  a = A.new
  p a.size, a.old, a.length
  class B
    attr_accessor :n
    def n = (@n || 1) + 1
    def n=(v); @n = v * 3; end
    alias m n
    alias m= n=
    def n = 77
  end
  b = B.new
  b.n = 2
  p b.n, b.m
  b.m = 3
  p b.m, b.n
  class C
    class << self
      attr_reader :k
      def k = 5
      alias j k
    end
    attr_reader :z
    def z = 1
    alias y z
    attr_reader :z
    alias x z
    def initialize = @z = 8
  end
  p C.k, C.j, C.new.z, C.new.y, C.new.x
  class D
    attr_reader :q
    def q = 1
    alias r q
    def r = 2
  end
  p D.new.q, D.new.r
end

module T4
  Pt = Struct.new(:x) do
    alias ox x
    def x = ox * 10
    alias lx x
  end
  q = Pt.new(4)
  p q.x, q.ox, q.lx
  class A
    attr_writer :w
    alias ow= w=
    def w=(v)
      self.ow = v * 2
    end
    alias lw= w=
    def w = @w
  end
  a = A.new
  a.w = 3
  p a.w
  a.lw = 4
  p a.w
  a.ow = 5
  p a.w
end

module T5
  class C
    class << self
      attr_reader :k
      def k = 5
    end
    singleton_class.alias_method :j, :k
  end
  p C.k
  p C.j
end

module T6
  class C
    class << self
      attr_accessor :k
      def k = (@k || 1) + 5
      alias j k
      def k=(v); @k = v * 2; end
      alias j= k=
    end
  end
  p C.k
  p C.j
  C.j = 4
  p C.k
  C.k = 5
  p C.j
end
