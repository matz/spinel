# A super to Enumerable's include? pulls each through an Enumerator, whose end
# is caught with setjmp: its method is no candidate for forced inlining, which
# gcc refuses ("can never be inlined because it uses setjmp").
class List
  include Enumerable
  def each
    yield 1
    yield 2
    self
  end
  def include?(x) = super
  def member?(x) = super
  def has(x) = include?(x)
end
list = List.new
p list.include?(2), list.include?(5), list.member?(1), list.has(5)

# and so does a blockless any? on an Enumerator
def some?(e) = e.any?
def every?(e) = e.all?(Integer)
gen = Enumerator.new { |y| y << nil; y << 3 }
p some?(gen), every?(gen), some?(Enumerator.new { |y| y << nil })
