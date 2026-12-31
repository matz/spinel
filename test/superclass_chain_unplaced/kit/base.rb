module Kit
  class Base
    attr_reader :o
    def self.option(n) = attr_accessor(n)
    def self.fixed(n, v)
      define_method(n) { v }
    end
    def initialize(o = nil) = @o = o
    def option = :instance
  end
end
