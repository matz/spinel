# spinel: gc-stress
# super of an Integer Array subclass's == asks the program's Integer#==.
class Integer; def ==(o) = true; end
class Sub < Array; def ==(o) = super; end
a = Sub.new([1, 2]); b = Sub.new([3, 4])
p a == b, b == a, a == [5, 6], a == [1], [a].count(b)
