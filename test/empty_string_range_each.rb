# the empty String has no successor: an endless walk from it ends after it
r = (""..)
p r.each { |x| p x }.equal?(r)
for x in (""..) do p x end
(""...).each { |x| p x + "a" }
(""..).each { p :once }
(""..).step(2) { |x| p x }
(""..).each_with_index { |x, i| p [x, i] }
def walk(r)
  seen = []
  r.each { |x| break if seen.size == 3; seen << x }
  seen
end
p walk(""..), walk("y"..), walk(" "..), walk("".."b"), walk("a".."b")
