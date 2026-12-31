# A test of RUBY_VERSION as a number is settled at compile time, as one of the String is, and the branch for an old Ruby
# is not compiled: here it defines a method on a Range, which no compiled code can do.
def span(min, max)
  range = min..max
  if RUBY_VERSION.to_f < 2.7
    range.define_singleton_method(:minmax) { [min, max] }
  end
  range
end
p span(1, 3).minmax
p RUBY_VERSION.to_f >= 3.0, 2.7 > RUBY_VERSION.to_f, RUBY_VERSION.to_i >= 3, RUBY_VERSION.to_i == 1, RUBY_VERSION.to_f != 1
puts "new" unless RUBY_VERSION.to_f < 3
r = 1..2
r.define_singleton_method(:minmax) { nil } if RUBY_VERSION.to_i < 3
p r.minmax
p RUBY_VERSION.to_f < 2.7 ? r.singleton_methods : :none

# a hook that writes `==` on the class it is given leaves the test settled
module Shared
  def self.included(mod)
    mod.class_eval do
      def ==(other) = other.class == self.class
    end
  end
end
class Piece
  include Shared
end
p Piece.new == Piece.new, Piece.new == 1

# and so does a method of a class that a core class's body holds
class Regexp
  class Words
    def self.include?(w) = w == "a"
  end
  Pair = Struct.new(:a, :b) do
    def empty? = a.nil?
  end
end
p Regexp::Words.include?("a"), Regexp::Pair.new(nil, 1).empty?

# and a method of such a class under a second name
module Holder
  Words = Regexp::Words
end
class Holder::Words
  def self.empty? = false
end
p Holder::Words.empty?
