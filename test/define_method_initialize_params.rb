# initialize written with define_method: new takes the parameters of its block

# one parameter
module C1
  class K
    define_method(:initialize) { |a| @x = a }
    attr_reader :x
  end
  k = K.new(3)
  p k.x
  class L
    define_method(:initialize) do |a, b = 2|
      @x = a + b
    end
    attr_reader :x
  end
  p L.new(3).x
end

# each kind of parameter, and a wrong count
module C2
  class K
    define_method(:initialize) { |a, b = 2, *r, k: 5, &q| @x = [a, b, r, k, q&.call] }
    attr_reader :x
  end
  p K.new(1).x, K.new(1, 3, 4, k: 6) { 9 }.x
  begin; K.new; rescue ArgumentError => e; puts e.message; end
  class M
    define_method(:initialize) { |a, b| @x = [a, b] }
    attr_reader :x
  end
  begin; M.new(1); rescue ArgumentError => e; puts e.message; end
  begin; M.new(1, 2, 3); rescue ArgumentError => e; puts e.message; end
  class N < M
    define_method(:initialize) { |a| super(a, a); @y = 1 }
  end
  p N.new(4).x
  class O
    define_method(:initialize) { @x = _1 }
    attr_reader :x
  end
  p O.new(4).x
  class Q
    define_method(:initialize) { @x = 3 }
    attr_reader :x
  end
  p Q.new.x
  begin; Q.new(1); rescue ArgumentError => e; puts e.message; end
  def self.mk(k, *a) = k.new(*a)
  p mk(M, 1, 2).x, mk(Q).x
end

# none
module C3
  class K
    define_method(:initialize) { @x = 5 }
    attr_reader :x
  end
  p K.new.x
end

# made by a macro
module C4
  class K
    def self.f(a) = define_method(:initialize) { |v| @a = a; @v = v }
    f 1
  end
  p K.new(2).instance_variables
end

# named by a macro
module C5
  class K
    def self.f(n) = define_method(n) { |a| @x = a }
    f :initialize
  end
  p K.new(3).instance_variables
end

# from a macro of the superclass
module C6
  class K
    def self.f(*names)
      define_method(:initialize) { |a, b| @x = a }
    end
  end
  class L < K
    f :x, :y
  end
  p L.new(1, 2).instance_variables
end

# with a list
module C7
  class K
    def self.f(*names)
      define_method(:initialize) do |*vals|
        names.zip(vals).each { |n, v| instance_variable_set("@#{n}", v) }
      end
      define_method(:h) { names.to_h { |n| [n, instance_variable_get("@#{n}")] } }
    end
  end
  class L < K
    f :x, :y
  end
  p L.new(1, 2).h
end
