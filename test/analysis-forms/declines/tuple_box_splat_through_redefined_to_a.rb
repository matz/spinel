# The loop over a table of tuples is left as written: the program defines
# Hash#to_a again, so a splat of an entry's Hash may change it, which a copy
# per entry would not show (CRuby prints [1], then [0]).
class Hash
  def to_a
    n = size
    clear
    [n]
  end
end
class C
  [[:a, {x: 1}]].each { |n, h| attr_reader n; p [*h], [*h] }
end
p C.instance_methods(false).sort
