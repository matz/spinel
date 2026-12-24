# Whether a class with method_missing is an Array's is told by its superclass,
# which may come from an included module. An include looks its module up among
# those of the includes ahead of it.
module Inlay; end
module Lends
  module Inlay
    class Array; end
  end
end
class Ahead
  include Lends
  include Inlay
  class Kid < Array
    def method_missing(n, *) = n == :to_ary ? [7, 8] : super
    def respond_to_missing?(n, all = false) = n == :to_ary
  end
end
class Behind
  include Inlay
  include Lends
  class Kid < Array
    def method_missing(n, *) = n == :to_ary ? [9, 10] : super
    def respond_to_missing?(n, all = false) = n == :to_ary
  end
end
a, b = Ahead::Kid.new
p [a, b]
a, b = Behind::Kid.new
p [a, b]

# the class comes from a module that an included module takes, or a prepended one
module Leaf
  class Array; def conv = 1; end
end
module Mid; include Leaf; end
module Front; class Array; def conv = 2; end; end
module Host
  include Mid
  class Kid < Array
    def respond_to_missing?(n, all = false) = n == :to_ary || super
    def method_missing(n, *a) = n == :to_ary ? [3, 4] : super
  end
end
module Fronted
  prepend Front
  include Mid
  class Kid < Array
    def respond_to_missing?(n, all = false) = n == :to_ary || super
    def method_missing(n, *a) = n == :to_ary ? [5, 6] : super
  end
end
a, b = Host::Kid.new
p [a, b]
a, b = Fronted::Kid.new
p [a, b]
