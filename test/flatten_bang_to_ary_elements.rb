# flatten! converts an element by its to_ary, and answers nil where nothing changed.
class A
  def to_ary = [3, [4]]
end
class N
  def to_ary = nil
end
class T < Time
  def to_ary = [5, 6]
end
class P; end
def e = (p yield) rescue puts("#{$!.class}: #{$!.message[0, 40]}")
[A.new, N.new, T.at(0), P.new, 1].each do |o|
  e { a = [0, o]; r = a.flatten!; [r.nil?, a.size] }
  e { a = [0, o]; r = a.flatten!(1); [r.nil?, a.size] }
  e { a = [0, o]; r = a.flatten!(0); [r.nil?, a.size] }
  e { a = [0, [o]]; r = a.flatten!; [r.nil?, a.size] }
  e { a = [0, 1].freeze; a.flatten!; 1 }
end
a = [1]; a << a
e { a.flatten! }
