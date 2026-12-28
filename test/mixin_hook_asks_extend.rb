# A mixin hook that asks the class about a class method it gets later
module CM; def cv = 2; end
module Asks
  def self.included(b) = p([b, b.respond_to?(:cv), (b.cv rescue :none)])
end

class A
  include Asks
  extend CM
end
p A.cv, A.respond_to?(:cv)

class B
  extend CM
  include Asks
end
p B.cv

module V
  def v = 1
  def self.included(b) = b.extend(ClassMethods)
  module ClassMethods; def cw = 3; end
end
module W
  def self.included(b) = p([b.respond_to?(:cw), b.include?(V)])
end
class C; include W; include V; end
class D; include V; include W; end
p C.cw, D.cw, C.new.v
