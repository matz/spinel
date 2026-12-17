# Enumerable's methods on a class that does `extend Enumerable` with a
# class-side each, called on the class held in a value (a local, a
# method's answer, an object's class): answered by the class's each, a
# class method of its own name coming first, and a subclass's own each.
def id(v) = v
class C
  extend Enumerable
  def self.each
    yield 3
    yield 1
    yield 2
  end
  def self.count = :own_count
end
class D < C
  def self.each
    yield 9
  end
end
k = C
p k.to_a
p k.map { |x| x * 2 }
p id(C).sort
p k.count
p id(D).to_a
p C.new.class.include?(2)
p [1, 2].map { |x| x + 1 }
k2 = [C, D][ARGV.size + 1]
p k2.min
