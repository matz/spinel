# A String subclass matcher whose class has a subclass with its own ===:
# a value of the upper class still matches by String#=== (its bytes),
# and the upper class's own == does not run.
class Base < String
  def ==(o) = true
end
class Sub < Base
  def ===(o) = false
end
t = Base.new("y")
case "z"
when t then p :hit
else p :miss
end
case "y"
when t then p :hit
else p :miss
end
r = ("z" in ^t)
p r
s = Sub.new("y")
case "y"
when s then p :hit
else p :miss
end
p s === "y"
