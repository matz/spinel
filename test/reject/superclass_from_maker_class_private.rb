# A superclass that a method call returns. private is a private method of the
# class: NoMethodError.
class Base; end
module D
  def self.make
    c = Class.new(Base) { def a = 1 }
    c.private :a
    c
  end
end
class S < D.make; end
p S.new.a
