# A call made before a later include brings a module's method of the name: Enumerable answers it, with
# the arguments and the block of the call, whatever parameters the module's method takes.
class Sub
  include Enumerable
  def each(&block) = [1, 2].each(&block)
end
class Other; def flat_map(s) = 0; end
p Sub.new.flat_map { |x| [x, 0] }
class Sub
  module M; def flat_map(s = false, &block) = 0; end
  include M
  def flat_map(...) = super
end
p Sub.new.flat_map

class Many
  include Enumerable
  def each(&block)
    [1, 2].each(&block)
    :each
  end
end
m = Many.new
r = m.flat_map { |x| [x, 0] }
puts r.equal?(m) ? "self" : r.inspect
r = m.map { |x| x + 1 }
puts r.equal?(m) ? "self" : r.inspect
r = m.select { |x| x > 1 }
puts r.equal?(m) ? "self" : r.inspect
r = m.group_by { |x| x.odd? }
puts r.equal?(m) ? "self" : r.inspect
r = m.partition { |x| x > 1 }
puts r.equal?(m) ? "self" : r.inspect
r = m.min_by { |x| -x }
puts r.equal?(m) ? "self" : r.inspect
r = m.detect { |x| x > 1 }
puts r.equal?(m) ? "self" : r.inspect
r = m.sum { |x| x * 3 }
puts r.equal?(m) ? "self" : r.inspect
r = m.any? { |x| x > 5 }
puts r.equal?(m) ? "self" : r.inspect
r = m.find_index { |x| x == 2 }
puts r.equal?(m) ? "self" : r.inspect
r = m.sort_by { |x| -x }
puts r.equal?(m) ? "self" : r.inspect
r = m.tally
puts r.equal?(m) ? "self" : r.inspect
r = m.first
puts r.equal?(m) ? "self" : r.inspect
r = m.max
puts r.equal?(m) ? "self" : r.inspect
r = m.to_set
puts r.equal?(m) ? "self" : r.inspect
r = m.each_slice(1) { |a| p a }
puts r.equal?(m) ? "self" : r.inspect
r = m.inject { |a, b| a + b }
puts r.equal?(m) ? "self" : r.inspect
class Many
  module Late
    def flat_map(s = false, &b) = [:late, s]
    def map(s = false, &b) = [:late, s]
    def select(s = false, &b) = [:late, s]
    def group_by(s = false, &b) = [:late, s]
    def partition(s = false, &b) = [:late, s]
    def min_by(s = false, &b) = [:late, s]
    def detect(s = false, &b) = [:late, s]
    def sum(s = false, &b) = [:late, s]
    def any?(s = false, &b) = [:late, s]
    def find_index(s = false, &b) = [:late, s]
    def sort_by(s = false, &b) = [:late, s]
    def tally(s = false, &b) = [:late, s]
    def first(s = false, &b) = [:late, s]
    def max(s = false, &b) = [:late, s]
    def to_set(s = false, &b) = [:late, s]
    def each_slice(s = false, &b) = [:late, s]
    def inject(s = false, &b) = [:late, s]
  end
  include Late
end
p m.flat_map
p m.map
p m.select
p m.group_by
p m.partition
p m.min_by
p m.detect
p m.sum
p m.any?
p m.find_index
p m.sort_by
p m.tally
p m.first
p m.max
p m.to_set
p m.each_slice
p m.inject

class Row < Array; end
r = Row.new
r << 1 << 2
p r.select { |x| x > 1 }
class Row
  module Late; def select(s = 1) = s; end
  include Late
end
p r.select
