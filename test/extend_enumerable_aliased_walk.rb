# On a class that extends Enumerable, a walk that Enumerable's reopening gives another way keeps its arguments and answer.
class Answer
  def equal?(o) = true
end
module Enumerable
  public def each_slice(n = 1)
    yield [:mine, n]
    :custom
  end
  def my_cons(n = 1, by: 0)
    yield [:cons, n, by]
    self
  end
  alias each_cons my_cons
  alias_method :reverse_each, :my_cons
  def each_entry
    yield 1
    Answer.new
  end
end
class K
  extend Enumerable
  def self.each; yield 3; yield 1; self; end
end
p K.each_slice { |x| p x }
p K.each_slice(4) { |x| p x }
p K.each_cons { |x| p x }
p K.each_cons(4, by: 5) { |x| p x }
p K.reverse_each(by: 2) { |x| p x }
p K.each_entry { |x| p x }.class
