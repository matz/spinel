# An alias of a define_method whose name the program computes keeps the
# method it had, after the ancestor defines the name again.
class A
  [:m, :o].each { |nm| define_method(nm) { nm } }
end
class B < A
  alias_method :n, :m
end
class A
  def m = :new
end
p B.new.n
