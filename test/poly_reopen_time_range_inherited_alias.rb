class Object
  def helper = 42
end
class Range
  alias h helper
end
xs = [(Time.at(1)..Time.at(2)), 0]
p xs[0].h
p (1..2).h
