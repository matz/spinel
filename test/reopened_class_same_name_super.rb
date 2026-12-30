# A class reopened under a superclass of its own last name: the compiler
# followed each body to each body again (hours for a dozen of them)
module A; class Doc; def name = "a"; end; end
module B
  class Doc < A::Doc; def m1 = 1; end
  class Doc < A::Doc; def m2 = 2; end
  class Doc < A::Doc; def m3 = 3; end
  class Doc < A::Doc; def m4 = 4; end
  class Doc < A::Doc; def m5 = 5; end
  class Doc < A::Doc; def m6 = 6; end
  class Doc < A::Doc; def m7 = 7; end
  class Doc < A::Doc; def m8 = 8; end
  class Doc < A::Doc; def m9 = 9; end
  class Doc < A::Doc; def m10 = 10; end
  class Doc < A::Doc; def m11 = 11; end
  class Doc < A::Doc; def m12 = 12; end
end
module Helper; def self.make(x = B::Doc.new) = x; end
class Other
  def initialize(d = Helper.make) = @d = d
  attr_reader :d
end
d = Other.new.d
puts d.name, d.m1 + d.m12
