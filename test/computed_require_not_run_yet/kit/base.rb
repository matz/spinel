module Kit
  module Opts
    def self.included(base) = base.extend(ClassMethods)
    module ClassMethods
      def limit(n) = @limit = n
      def top = @limit
    end
  end
  class Base
    def self.option(n) = attr_accessor(n)
    def self.also(a, b) = alias_method(a, b)
    def self.fixed(n, v)
      define_method(n) { v }
    end
    def self.constant(n, v) = const_set(n, v)
  end
end
