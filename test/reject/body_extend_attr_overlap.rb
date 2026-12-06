# spinel: reject-unsupported: Object#extend is not supported
# Two method-body extends whose modules collide via an attr_reader and a def
# of the same name have call-order-dependent dispatch and must be refused.
module M
  attr_reader :x
end

module N
  def x = 99
end

class C
  def self.a
    extend M
  end

  def self.b
    extend N
  end
end

C.b
C.a
p C.x
