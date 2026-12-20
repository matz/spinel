# A saved lookup can find a gap before a builtin becomes visible.
# spinel: defer-refusals: 2:Child map Child kernel
# spinel: defer-message: instance_method of a builtin method
class Other
  def map = :other
  def select = :other
end
class Child
  def map = :child
  def select = :child
end

klass = ARGV.empty? ? Child : Other
read = -> { klass.instance_method(:map) }
selection = -> { klass.instance_method(:select) }
puts read.call.owner
class Child
  remove_method :map, :select
end
begin
  read.call
rescue NameError => e
  puts e.name, e.receiver
end
# The private Kernel method is already visible.
begin
  selection.call
rescue NotImplementedError
  puts "kernel"
end
class Child
  include Enumerable
end
read.call
