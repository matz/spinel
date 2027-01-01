# Each of Enumerable's methods after the class's own def of the name is removed.
class S0
  include Enumerable
  def each; yield 1; yield 2; end
  def all?(*) = 9
  remove_method :all?
end
p [:all, S0.new.all?{ |x| x > 0 }]
class S1
  include Enumerable
  def each; yield 1; yield 2; end
  def any?(*) = 9
  remove_method :any?
end
p [:any, S1.new.any?{ |x| x > 1 }]
class S2
  include Enumerable
  def each; yield 1; yield 2; end
  def chain(*) = 9
  remove_method :chain
end
p [:chain, S2.new.chain([3]).to_a]
class S3
  include Enumerable
  def each; yield 1; yield 2; end
  def chunk_while(*) = 9
  remove_method :chunk_while
end
p [:chunk_while, S3.new.chunk_while{ |a, b| b == a + 1 }.to_a]
class S4
  include Enumerable
  def each; yield 1; yield 2; end
  def count(*) = 9
  remove_method :count
end
p [:count, S4.new.count]
class S5
  include Enumerable
  def each; yield 1; yield 2; end
  def cycle(*) = 9
  remove_method :cycle
end
p [:cycle, S5.new.cycle(2) { |x| print x }]
class S6
  include Enumerable
  def each; yield 1; yield 2; end
  def detect(*) = 9
  remove_method :detect
end
p [:detect, S6.new.detect{ |x| x > 1 }]
class S7
  include Enumerable
  def each; yield 1; yield 2; end
  def drop(*) = 9
  remove_method :drop
end
p [:drop, S7.new.drop(1)]
class S8
  include Enumerable
  def each; yield 1; yield 2; end
  def drop_while(*) = 9
  remove_method :drop_while
end
p [:drop_while, S8.new.drop_while{ |x| x < 2 }]
class S9
  include Enumerable
  def each; yield 1; yield 2; end
  def each_cons(*) = 9
  remove_method :each_cons
end
p [:each_cons, S9.new.each_cons(2).to_a]
class S10
  include Enumerable
  def each; yield 1; yield 2; end
  def each_entry(*) = 9
  remove_method :each_entry
end
p [:each_entry, S10.new.each_entry.to_a]
class S11
  include Enumerable
  def each; yield 1; yield 2; end
  def each_slice(*) = 9
  remove_method :each_slice
end
p [:each_slice, S11.new.each_slice(1).to_a]
class S12
  include Enumerable
  def each; yield 1; yield 2; end
  def each_with_index(*) = 9
  remove_method :each_with_index
end
p [:each_with_index, S12.new.each_with_index.to_a]
class S13
  include Enumerable
  def each; yield 1; yield 2; end
  def each_with_object(*) = 9
  remove_method :each_with_object
end
p [:each_with_object, S13.new.each_with_object([]) { |x, m| m << x }]
class S14
  include Enumerable
  def each; yield 1; yield 2; end
  def entries(*) = 9
  remove_method :entries
end
p [:entries, S14.new.entries]
class S15
  include Enumerable
  def each; yield 1; yield 2; end
  def filter(*) = 9
  remove_method :filter
end
p [:filter, S15.new.filter{ |x| x > 1 }]
class S16
  include Enumerable
  def each; yield 1; yield 2; end
  def filter_map(*) = 9
  remove_method :filter_map
end
p [:filter_map, S16.new.filter_map{ |x| x * 2 if x > 1 }]
class S17
  include Enumerable
  def each; yield 1; yield 2; end
  def find(*) = 9
  remove_method :find
end
p [:find, S17.new.find{ |x| x > 1 }]
class S18
  include Enumerable
  def each; yield 1; yield 2; end
  def find_index(*) = 9
  remove_method :find_index
end
p [:find_index, S18.new.find_index(2)]
class S19
  include Enumerable
  def each; yield 1; yield 2; end
  def flat_map(*) = 9
  remove_method :flat_map
end
p [:flat_map, S19.new.flat_map{ |x| [x, x] }]
class S20
  include Enumerable
  def each; yield 1; yield 2; end
  def group_by(*) = 9
  remove_method :group_by
end
p [:group_by, S20.new.group_by{ |x| x.odd? }]
class S21
  include Enumerable
  def each; yield 1; yield 2; end
  def include?(*) = 9
  remove_method :include?
end
p [:include, S21.new.include?(2)]
class S22
  include Enumerable
  def each; yield 1; yield 2; end
  def inject(*) = 9
  remove_method :inject
end
p [:inject, S22.new.inject(:+)]
class S23
  include Enumerable
  def each; yield 1; yield 2; end
  def map(*) = 9
  remove_method :map
end
p [:map, S23.new.map{ |x| x + 1 }]
class S24
  include Enumerable
  def each; yield 1; yield 2; end
  def max(*) = 9
  remove_method :max
end
p [:max, S24.new.max]
class S25
  include Enumerable
  def each; yield 1; yield 2; end
  def max_by(*) = 9
  remove_method :max_by
end
p [:max_by, S25.new.max_by{ |x| -x }]
class S26
  include Enumerable
  def each; yield 1; yield 2; end
  def min(*) = 9
  remove_method :min
end
p [:min, S26.new.min]
class S27
  include Enumerable
  def each; yield 1; yield 2; end
  def min_by(*) = 9
  remove_method :min_by
end
p [:min_by, S27.new.min_by{ |x| -x }]
class S28
  include Enumerable
  def each; yield 1; yield 2; end
  def minmax(*) = 9
  remove_method :minmax
end
p [:minmax, S28.new.minmax]
class S29
  include Enumerable
  def each; yield 1; yield 2; end
  def none?(*) = 9
  remove_method :none?
end
p [:none, S29.new.none?]
class S30
  include Enumerable
  def each; yield 1; yield 2; end
  def one?(*) = 9
  remove_method :one?
end
p [:one, S30.new.one?]
class S31
  include Enumerable
  def each; yield 1; yield 2; end
  def partition(*) = 9
  remove_method :partition
end
p [:partition, S31.new.partition{ |x| x > 1 }]
class S32
  include Enumerable
  def each; yield 1; yield 2; end
  def reduce(*) = 9
  remove_method :reduce
end
p [:reduce, S32.new.reduce(1) { |a, b| a + b }]
class S33
  include Enumerable
  def each; yield 1; yield 2; end
  def reject(*) = 9
  remove_method :reject
end
p [:reject, S33.new.reject{ |x| x > 1 }]
class S34
  include Enumerable
  def each; yield 1; yield 2; end
  def reverse_each(*) = 9
  remove_method :reverse_each
end
p [:reverse_each, S34.new.reverse_each.to_a]
class S35
  include Enumerable
  def each; yield 1; yield 2; end
  def select(*) = 9
  remove_method :select
end
p [:select, S35.new.select{ |x| x > 1 }]
class S36
  include Enumerable
  def each; yield 1; yield 2; end
  def slice_when(*) = 9
  remove_method :slice_when
end
p [:slice_when, S36.new.slice_when{ |a, b| b > a }.to_a]
class S37
  include Enumerable
  def each; yield 1; yield 2; end
  def sort(*) = 9
  remove_method :sort
end
p [:sort, S37.new.sort]
class S38
  include Enumerable
  def each; yield 1; yield 2; end
  def sort_by(*) = 9
  remove_method :sort_by
end
p [:sort_by, S38.new.sort_by{ |x| -x }]
class S39
  include Enumerable
  def each; yield 1; yield 2; end
  def sum(*) = 9
  remove_method :sum
end
p [:sum, S39.new.sum]
class S40
  include Enumerable
  def each; yield 1; yield 2; end
  def take(*) = 9
  remove_method :take
end
p [:take, S40.new.take(1)]
class S41
  include Enumerable
  def each; yield 1; yield 2; end
  def take_while(*) = 9
  remove_method :take_while
end
p [:take_while, S41.new.take_while{ |x| x < 2 }]
class S42
  include Enumerable
  def each; yield 1; yield 2; end
  def tally(*) = 9
  remove_method :tally
end
p [:tally, S42.new.tally]
class S43
  include Enumerable
  def each; yield 1; yield 2; end
  def to_a(*) = 9
  remove_method :to_a
end
p [:to_a, S43.new.to_a]
class S44
  include Enumerable
  def each; yield 1; yield 2; end
  def to_h(*) = 9
  remove_method :to_h
end
p [:to_h, S44.new.to_h{ |x| [x, 1] }]
class S45
  include Enumerable
  def each; yield 1; yield 2; end
  def to_set(*) = 9
  remove_method :to_set
end
p [:to_set, S45.new.to_set.size]
class S46
  include Enumerable
  def each; yield 1; yield 2; end
  def uniq(*) = 9
  remove_method :uniq
end
p [:uniq, S46.new.uniq]
class S47
  include Enumerable
  def each; yield 1; yield 2; end
  def zip(*) = 9
  remove_method :zip
end
p [:zip, S47.new.zip([5, 6])]
