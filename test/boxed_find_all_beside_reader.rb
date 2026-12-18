# find_all with a block on a value of more than one type, where a class of
# the program has a reader of that name: the call's value is the reader's or
# the Enumerable walk's.
class X
  attr_reader :detect, :collect_concat, :find_all
  def initialize; @detect = 1; @collect_concat = 2; @find_all = 3; end
end
class Y
  include Enumerable
  def each; yield 3; yield 1; yield 4; end
end
y = [Y, []][0].new
p y.collect_concat { |v| [v, v] }
p y.find_all { |v| v > 1 }
z = [Y, X][1].new
p z.find_all { |v| v > 1 }, z.collect_concat
a = [X.new, [1, 5]][0]
p a.find_all { |v| v > 1 }
b = [X.new, [1, 5]][1]
p b.find_all { |v| v > 1 }
h = [X.new, { a: 1, b: 2 }][1]
p h.find_all { |k, v| v > 1 }
