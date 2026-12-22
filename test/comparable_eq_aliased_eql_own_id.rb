# a class with an equal? and an __id__ of its own: two objects whose <=> is not
# 0 are two Hash keys all the same
class Both
  include Comparable
  def equal?(o) = true
  define_method(:__id__) { 0 }
  def <=>(o) = 1
  def hash = 0
  alias eql? ==
end
a = Both.new
b = Both.new
p({ a => 1 }[b], { a => 1 }[a], [a, b].uniq.size)
