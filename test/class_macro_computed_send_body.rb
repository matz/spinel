# A computed send in a method a class macro defines calls the methods the macro declared

# over the names
module D1
  class S2
    def self.fields(*names)
      attr_reader(*names)
      define_method(:hh) { names.map { |n| [n, send(n)] } }
    end
  end
  class Pt < S2
    fields :x, :y
    def initialize(a, b) = (@x = a; @y = b)
  end
  p Pt.new(1, 2).hh
end

# of a parameter
module D2
  class S2
    def self.fields(*names)
      attr_reader(*names)
      define_method(:hh) { |q| send(q) }
    end
  end
  class Pt < S2
    fields :x, :y
    def initialize(a, b) = (@x = a; @y = b)

  end
  p Pt.new(1, 2).hh(:x)
end

# public_send
module D3
  class S2
    def self.fields(*names)
      attr_reader(*names)
      define_method(:hh) { names.to_h { |n| [n, public_send(n)] } }
    end
  end
  class Pt < S2
    fields :x, :y
    def initialize(a, b) = (@x = a; @y = b)
  end
  p Pt.new(1, 2).hh
end
