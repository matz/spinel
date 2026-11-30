# A method that returns an empty [] or {} early and nil otherwise answers
# the empty Array or Hash, not nil.
def g(v)
  return [] if v.zero?
  nil
end
p g(0), g(1)
def h(v)
  return {} if v.zero?
  nil
end
p h(0), h(1)
p g(0).size
