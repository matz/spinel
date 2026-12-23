# A method of the name that the program undefines or removes is not called:
# the boxed receiver's index { } or rindex { } raises NoMethodError.
class Row
  attr_reader :index

  def initialize = @index = 3
end
class Kid < Row
  undef_method :index
end
class NilClass
  def index = :n
  def rindex = :n
end
class NilClass
  undef_method :index
  remove_method :rindex
end
class Range
  def rindex = :r
  remove_method :rindex
end
class Hash
  def index = :h
  undef_method :index
end

def try
  p yield
rescue NoMethodError => e
  puts e.message[/.*for (an instance of \w+|nil)/]
end

[Kid.new, nil, {a: 1}, [7, 1]].each { |v| try { v.index { |x| x == 1 } } }
[nil, (1..2), [7, 1]].each { |v| try { v.rindex { |x| x == 1 } } }
