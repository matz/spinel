# super_method of a Method read through parentheses or out of an Array
# answers the parent, and a class method's names the class it was taken on.
class P
  def self.tag = self
  def inst = 1
end
class C < P
  def self.tag = super
  def inst = super
end
class D < C; end
m = C.method(:tag)
p m.super_method.owner
p m.super_method.call
x = (nil; C.method(:tag))
p x.super_method.name
p x.super_method.owner
i = (nil; C.new.method(:inst))
p i.super_method.owner
p i.super_method.call
y = [C.new.method(:inst)][0]
p y.super_method.owner
p y.super_method.call
p y.super_method.super_method
p D.method(:tag).owner
p D.method(:tag).super_method.owner
p C.new.method(:inst).super_method.owner
