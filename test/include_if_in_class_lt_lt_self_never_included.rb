module T
  def hi = "hi"
end
class A
  class << self
    include(T) if true
  end
end
p A.hi
