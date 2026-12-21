# `alias eql? ==` where the == is a module's, not the core Comparable's
module Never
  define_method(:==) { |o| false }
end
class A
  include Comparable
  include Never
  def <=>(o) = 0
  def hash = 0
  alias eql? ==
end
p({ A.new => 1 }[A.new], A.new == A.new)

# a Comparable of the program's own
module M
  module Comparable; end
  class C
    include Comparable
    def <=>(o) = 0
    def hash = 0
    alias eql? ==
  end
end
p({ M::C.new => 1 }[M::C.new])
