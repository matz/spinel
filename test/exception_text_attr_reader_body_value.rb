# The value of an exception class's body that ends in a message reader: the
# names, where the value is read.
class A < StandardError
  attr_reader :message, :code
end

x = class B < A
  attr_accessor :message, :other
end
p x

y = (class C < A; attr_reader "to_s"; end)
p y

w = module Mo
  class D < A
    attr_reader :cause
  end
end
p w

class E < A
  class F < A
    attr_reader :message
    def initialize(m) = @message = "own #{m}"
    attr_reader :code
  end
end

begin
  raise E::F, "x"
rescue => e
  p e.message
end
