module Kit
  class Base
    def self.opts(o)
      define_method(:opts) { super().merge(o) }
    end
    def self.fixed(n, v)
      define_method(n) { v }
    end
    def opts = { a: 1 }
  end
end
