# A remove_method takes away the def that stood in a builtin method's place,
# and nothing answers the name then: the builtin's own method is gone too,
# unless a class or module above the builtin has one. Asked of a receiver of a
# known class, of a boxed one, in a method and in a block, and of respond_to?
# with a name written out and one the run gives.

class String
  alias old_upcase upcase
  def upcase = 6
  p "a".upcase
  remove_method :upcase

  alias old_swapcase swapcase
  def swapcase = 7
  undef swapcase
end

class Hash
  def keys = 6
  remove_method :keys
end

class Array
  def first = 6
  remove_method :first
  def include?(x) = 6
  remove_method :include?
end

class Integer
  def succ = 6
  remove_method :succ
  def abs = 6
  remove_method :abs
  def zero? = 6
  remove_method :zero?
end

def attempt
  yield
rescue NoMethodError => e
  e.message
end

mixed = [+"q", :a]

# a known class
p attempt { "a".upcase }
p attempt { { a: 1 }.keys }
p attempt { 3.succ }

# boxed
p(mixed.map { |v| attempt { v.upcase } })
p attempt { [{ a: 1 }, nil][0].keys }
p attempt { [3, nil][0].succ }

# in a method defined after the removal, and in a proc
def up(x) = x.upcase
p attempt { up(+"b") }
p up(:b)
pr = proc { |v| v.upcase }
p attempt { pr.call(+"c") }
p pr.call(:c)

# a class or module above the builtin answers
p [4, 5].first, [4, 5].include?(5), [[4], 1..2].map { |v| v.first }
p 0.zero?, 3.zero?, -3.abs

# an alias made before keeps the builtin's method
p "a".old_upcase, "a".old_swapcase
p [+"q", 1][0].old_upcase, [+"q", 1][0].old_swapcase

# respond_to?
p "a".respond_to?(:upcase), "a".respond_to?(:swapcase), "a".respond_to?(:old_upcase)
p(mixed.map { |v| v.respond_to?(:upcase) })
def ask(x, n) = x.respond_to?(n)
def ask_upcase(x) = x.respond_to?(:upcase)
names = [:upcase, :swapcase, :size, :nothing]
names.each { |n| p [n, mixed.map { |v| v.respond_to?(n) }, "a".respond_to?(n), ask(+"a", n), ask(:a, n)] }
p ask(+"a", "upcase"), ask(nil, "upcase")
p ask_upcase(+"a"), ask_upcase(:a)
