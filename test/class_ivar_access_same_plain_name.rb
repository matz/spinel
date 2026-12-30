# An instance variable of a class read and written through its constant, where another class has the same plain name
module A
  class K
    def self.nm = name
  end
  module Reg; end
end
class K2; end
module B
  class K
    @cs = 4
    def self.cs = @cs
    def self.nm = name
  end
  p K.instance_variable_get(:@cs)
  K.instance_variable_set(:@cs, 5)
  p K.cs, K.instance_variable_defined?(:@cs), K.instance_variable_defined?(:@zz)
  module Reg
    @list = [1]
    class << self
      attr_reader :list
    end
  end
  Reg.class_eval { @list = @list + [2] }
  p Reg.list
end
p B::K.instance_variable_get(:@cs), A::K.instance_variable_get(:@cs)
A::K.instance_variable_set(:@cs, "a")
p A::K.instance_variable_get(:@cs), B::K.cs, A::K.nm, B::K.nm
p A::K.singleton_methods.sort, B::K.singleton_methods.sort
module C
  class K < B::K
  end
  p K.instance_variable_get(:@cs)
  class K
    @cs = :c
  end
  p K.instance_variable_get(:@cs), K.cs
end
