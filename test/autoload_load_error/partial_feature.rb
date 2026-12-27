module AleLib
  module Partial
    X = 1 unless const_defined?(:X)
    class K
    end
    class Err < StandardError
    end
    class Inner
      def hi = "hi"
    end
    def self.hello = "hello"
  end
end
gem 'ale_no_such_gem'
