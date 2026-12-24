# instance_methods(false) in a `class << self` def of a class with a
# subclass lists the methods of the class that receives the call.
class A
  class << self
    def own = instance_methods(false).sort
  end
  def a1 = 1
end

class B < A
  def b1 = 1
end

[A, B].each do |k|
  begin
    p k.own
  rescue NotImplementedError => e
    puts e.message
  end
end
