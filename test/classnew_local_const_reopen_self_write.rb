# A Class.new kept in a local, assigned to a constant and reopened by a
# class header, when the local is later written with its own value.
k = Class.new do
  def hi = "hi"
end
K = k
class K
  def ho = "ho"
end
p K.new.hi
p K.new.ho
k = k
p k.new.hi
