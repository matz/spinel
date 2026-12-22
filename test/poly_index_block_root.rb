# With rindex on Object and on NilClass, a boxed Array keeps its own rindex.
class Object
  def rindex = :d
end
class NilClass
  def rindex = :n
end

v = [[9, 1, 1], nil][0]
p v.rindex { |x| x == 1 }
