class OptsA < Struct; end
class OptsA
  def self.new(*a) = [:late_new, a]
end
XA = OptsA.new(:a)
p XA

class OptsB < Struct; end
class OptsB
  class << self
    def new(*a) = [:late_singleton_new, a]
  end
end
XB = OptsB.new(:a)
p XB

class OptsC < Struct
  def tag = 1
end
class OptsC
  def self.new(*a) = [:after_tag, a]
end
XC = OptsC.new(:a)
p XC

class Base < Struct; end
class Base
  def self.new(*a) = :reopened
end
class Leaf < Base; end
XD = Leaf.new(:a)
p XD

class Plain < Struct; end
class Plain
  def tag = 2
end
class PlainLeaf < Plain.new(:v); end
p PlainLeaf.new(3).v
