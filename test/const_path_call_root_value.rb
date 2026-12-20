# The call at the root of a constant path answers a class or module: a call
# that answers anything else raises TypeError, and the mixin and new forms
# run the call once, as CRuby does.
module Outer
  module Inner
    VALUE = 2
    module Deep
      def deep = "deep"
    end
    module Other
      def other = "other"
    end
  end

  class Klass
    def initialize
      puts "new"
    end
  end
end

def own(tag)
  puts "called #{tag}"
  Outer
end

def bad(x) = 5

begin
  p bad(1)::Inner
rescue TypeError => e
  puts e.message
end

begin
  p bad(2)::Inner::VALUE
rescue TypeError => e
  puts e.message
end

begin
  bad(3)::Inner::X = 1
rescue TypeError => e
  puts e.message
end

begin
  p bad(4)::Klass.new
rescue TypeError => e
  puts e.message
end

class A
  include own(5)::Inner::Deep
  extend own(6)::Inner::Other
end

p A.new.deep
p A.other

o = own(7)::Klass.new
p o.class
p own(8)::Klass.new.class
