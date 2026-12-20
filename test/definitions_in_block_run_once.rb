# A block that surely runs once (1.times, [x].each, tap) runs the class and
# module bodies in it as the top level would.
1.times do
  class Opt
    def to_ary = [1, 2]
  end
end
def apart(o)
  e, f = o
  [e, f]
end
p apart(Opt.new)
a, b = Opt.new
p [a, b]

[:once].each do
  Row = Struct.new(:x)
  class << Row
    alias saved []
    def [](n) = saved(n + 1)
  end
end
p Row[1]

tap do
  class Root; def n = :root; end
  module Dep2; def n = :dep2; end
  module M2; def n = [:m2, super]; end
  class D < Root
    include M2
  end
  module M2; include Dep2; end
  p D.new.n
end

1.times do
  module Validations
    class LengthValidator; end
    module ClassMethods
      def find_v(key) = const_get(key)
    end
    def self.included(base) = base.extend(ClassMethods)
  end
  class Person
    include Validations
  end
  p Person.find_v("LengthValidator")
end
