# A superclass that a method call returns. A block that may run at once reads the local Class.new is assigned to.
module D
  def self.make
    k = Class.new { [1].each { @v = k } }
    k
  end
end
class S < D.make; end
p S.superclass.instance_variable_get(:@v)
