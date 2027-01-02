# A module's def that replaces its own accessor answers below the class that
# includes the module, and so does a class's def over a module's accessor

module T1
  module W
    attr_reader :cas
    def cas(a) = a
  end
  class R
    include W
  end
  class S < R; end
  p S.new.cas(1)
  p R.new.cas(1)
end

module T2
  module W
    attr_accessor :v
    def v=(x); @v = x * 2; end
    def v = @v + 1
  end
  class R; include W; end
  class S < R; end
  class T < S; end
  [R, S, T].each { |k| o = k.new; o.v = 4; p o.v }
  s = S.new
  s.v = 3
  p s.v
end

module T3
  module W
    attr_reader :cas
    def cas(a) = a
    alias other cas
  end
  class R
    include W
    def initialize = @cas = 9
  end
  class S < R
    def both = [cas(2), other(3), send(:cas, 4), public_send(:cas, 5)]
  end
  p S.new.both, S.new.respond_to?(:cas), S.instance_method(:cas).arity
end

module T4
  module W
    attr_reader :cas
  end
  class R
    include W
    def initialize = @cas = 7
  end
  class S < R; end
  p R.new.cas, S.new.cas
  module W
    def cas = 70
  end
  p R.new.cas, S.new.cas
end

module T5
  module W
    attr_reader :cas
    def cas(a = 2) = super() + a + @cas
  end
  module V
    def cas = 100
  end
  class R
    include V
    include W
    def initialize = @cas = 7
  end
  class S < R
    def cas(a) = super(a) + 1000
  end
  p R.new.cas, S.new.cas(5)
  [R.new, S.new].each { |o| p o.cas(1) }
end

module T6
  module W
    attr_reader :cas
    alias old cas
    def cas = old * 2
    alias again cas
  end
  class R
    include W
    def initialize = @cas = 7
  end
  class S < R; end
  p R.new.cas, R.new.old, R.new.again, S.new.cas, S.new.old, S.new.again
end

module T7
  module M
    attr_accessor :x
  end
  class P
    include M
    def x = (@x || 1) * 10
    def x=(v); @x = v + 1; end
  end
  class S < P; end
  class T < S; end
  [P, S, T].each { |k| o = k.new; o.x = 3; p o.x }
  s = S.new
  s.x = 4
  p s.x
end

module T8
  module A
    attr_reader :x
    def x = 5
  end
  module B
    include A
  end
  module C
    attr_reader :x
  end
  class P; include B; end
  class S < P; end
  class P2; include C; include B; end
  class S2 < P2; end
  class P3; include B; include C; end
  class S3 < P3; end
  p P.new.x, S.new.x, P2.new.x, S2.new.x, P3.new.x, S3.new.x
end

module T9
  module A
    attr_reader :x
    def x = 5
  end
  class P
    include A
    attr_reader :x
    def initialize = @x = 2
  end
  class S < P; end
  class T < S
    def x = super + 100
  end
  p P.new.x, S.new.x, T.new.x
end
