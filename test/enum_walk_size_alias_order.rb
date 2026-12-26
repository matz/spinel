# A size that is an alias of count gives a blockless walk its size from where
# the alias is made on
module Counted
  include Enumerable
  alias size count
end
class Late
  include Enumerable
  def each; yield 1; yield 2; end
end
def early = Late.new.each_entry.size
def late = Late.new.each_entry.size
p early, Late.new.reverse_each.size
class Late
  include Counted
end
p late, Late.new.reverse_each.size

class Reopened
  include Enumerable
  def each; yield 1; yield 2; end
  p new.each_entry.size
  alias size count
  p new.each_entry.size
end
class Under < Reopened; end
p Under.new.each_entry.size

# a module included at the top level is Object's, not BasicObject's
class Plain
  include Enumerable
  def each; yield 1; yield 2; end
end
p Plain.new.each_entry.size
include Counted
class Bare < BasicObject
  include ::Enumerable
  def each; yield 1; yield 2; end
end
class BareCounted < BasicObject
  include ::Counted
  def each; yield 1; yield 2; end
end
p Plain.new.each_entry.size, Bare.new.each_entry.size, BareCounted.new.each_entry.size

# An alias under a condition: each_with_object counts
class Perhaps
  include Enumerable
  def each; yield 1; yield 2; self; end
end
class Perhaps; alias size count if ARGV.empty?; end
[Perhaps.new, [1]].each { |o| p o.each_with_object([]).size }
[Perhaps.new, [1]].each { |o| p o.group_by.to_a }

# An alias that a later statement takes away
class Taken
  include Enumerable
  def each; yield 1; yield 2; self; end
end
class Taken; alias size count; end
[Taken.new, [1]].each { |o| p [o.each_entry.size, o.reverse_each.size, o.each_with_object([]).size, o.map.size] }
class Taken; remove_method :size; end
[Taken.new, [1]].each { |o| p [o.each_entry.size, o.reverse_each.size, o.each_with_object([]).size, o.map.size] }

class Undone
  include Enumerable
  def each; yield 1; yield 2; self; end
end
def sizes(list) = list.each { |o| p [o.each_entry.size, o.reverse_each.size, o.each_with_object([]).size] }
class Undone; alias size count; end
sizes([Undone.new, [1]])
class Undone; undef size; end
