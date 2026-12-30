module Kit
  module P
    class Base
    DEF = { a: 1 }
    attr_reader :o
    def self.fixed(n, v)
      define_method(n) { v }
    end
    def self.option(n) = attr_accessor(n)
    def initialize(o = nil) = @o = o
    end
  end
end
