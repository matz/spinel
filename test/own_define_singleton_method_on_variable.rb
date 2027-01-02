# a define_singleton_method of the class's own, called on an object a variable or a constant holds
class Table
  attr_reader :made
  def initialize = @made = []
  def define_singleton_method(name, &b)
    @made << [name, b.call(2)]
    self
  end
end
t = Table.new
k = 10
t.define_singleton_method(:zip) { |x| x * k }
p t.made, t.respond_to?(:zip)
def go(n)
  t = Table.new
  t.define_singleton_method(:zap) { |x| x + n }
  t.made
end
p go(5)
T = Table.new
T.define_singleton_method(:zop) { |x| x }
p T.made
$t = Table.new
$t.define_singleton_method(:zup) { |x| -x }
p $t.made
class Holder
  def initialize = @t = Table.new
  def run
    @t.define_singleton_method(:zep) { |x| x + 1 }
    @t.made
  end
end
p Holder.new.run
