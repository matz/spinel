class Root
  def self.label = :root
end
class Mid < Root
  def label
    self.class.label
  end
end
class Leaf < Mid
  def self.label = :leaf
end
p Mid.new.label
p Leaf.new.label
