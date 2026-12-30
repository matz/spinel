# singleton_methods and methods(false) of a class or module named by its path
module Outer
  module Inner
    class << self
      def parse(x) = x

      private

      def hidden = 1
    end
  end

  class Base
    def self.made = 1
  end

  class Sub < Base
    def self.own = 2
  end

  class String
    def self.mine = 3
  end

  class Empty
  end
end

p Outer::Inner.singleton_methods
p Outer::Inner.singleton_methods(false)
p Outer::Sub.singleton_methods.sort
p Outer::Sub.singleton_methods(false)
p Outer::Sub.methods(false)
p Outer::String.singleton_methods
p ::Outer::Empty.singleton_methods
puts Outer::Inner.singleton_methods.include?(:hidden)
puts ::Outer::Base.singleton_methods.map(&:to_s).join(",")

# ::String is the builtin
class String
  def self.reopened = 1
end
p ::String.singleton_methods.include?(:try_convert), ::String.singleton_methods.include?(:reopened)
p Outer::String.singleton_methods
