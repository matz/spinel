# max(n) and min(n) read a nil n as the count left out, also where n is an
# attribute of an object read out of a mixed Array, which may answer nil;
# an Integer n still takes that many.
class Cfg
  attr_accessor :n
end
c = [1, Cfg.new].last
p [5, 9, 7].max(c.n)
p [5, 9, 7].min(c.n)
p [5.0, 1.5].max(c.n)
p ["a", "b"].min(c.n)
p [[1, 2], [3]].flatten(c.n)
c.n = 2
p [5, 9, 7].max(c.n)
p [5, 9, 7].min(c.n)
