# A class's bare call of a name Enumerable has runs that module's method, not the top-level def
def first(x) = (@f ||= []) << x
class En0
  include Enumerable
  def each = yield(5)
end
class En < En0
  def go = first(1)
end
p En.new.go, first(9)
