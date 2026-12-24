class Parent
  def add(x) = "parent#{x}"
  alias push add
end
class Doc < Parent
  def add(x) = "doc#{x}"
end
p Doc.new.push(1)
p Parent.instance_method(:push).original_name
p Doc.new.method(:push).original_name
