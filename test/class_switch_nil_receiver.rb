class Root
  def self.label = :root
end
class Mid < Root
end
class Leaf < Mid
  def self.label = :leaf
end
def label(x)
  x.class.label
rescue NoMethodError
  :missing
end
p label(Mid.new)
p label(Leaf.new)
p label(nil)

class NilClass
  def self.answer = :nil_class
end
class Mid
  def self.answer = :mid
end
class Leaf
  def self.answer = :leaf
end
def answer(x)
  x.class.answer
end
p answer(Mid.new)
p answer(Leaf.new)
p answer(nil)
