# `alias eql? ==` in a class that includes a Comparable of the program's own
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
