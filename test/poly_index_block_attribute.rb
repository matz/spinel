# A boxed instance of a class that has index or rindex as an attribute or a
# member returns it for index { } and rindex { }.
class Row
  attr_reader :index, :rindex

  def initialize
    @index = 3
    @rindex = 4
  end
end
class Heir < Row
end
module Mixed
  attr_accessor :rindex
end
class Mix
  include Mixed
end
Member = Struct.new(:rindex)
Point = Data.define(:index)
# a reopened builtin's attribute leaves the other receivers as they are
class Enumerator
  attr_reader :rindex
end
class Other
end

def try
  p yield
rescue NoMethodError => e
  puts e.message[/.*for an instance of \w+/]
end

[Row.new, Heir.new, [7, 1]].each do |v|
  try { v.index { |x| x == 1 } }
  try { v.rindex { |x| x == 1 } }
end
[Mix.new, Member.new(5), Other.new, [1, 7]].each { |v| try { v.rindex { |x| x == 1 } } }
[Point.new(6), [7, 1]].each { |v| try { v.index { |x| x == 1 } } }
