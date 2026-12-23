# With a program class owning `<<`, a push onto a local Array written as
# the last statement of `(a; x)` is still element evidence for that Array,
# and the class's own `<<` still runs through the same form
class Q
  attr_reader :got
  def initialize = @got = []
  def <<(task)
    @got.push(task)
    self
  end
end
names = []
(1; names) << :x
names << 3
p names
q = Q.new
(1; q) << "t"
q << 2
p q.got
more = []
("e".dup; more) << ("b#{more.size}").to_sym
more << 3.5
p more
