# A super that passes a splat to a method Enumerable gives the class: the
# argument count the run brings picks the form, and a count the method does
# not take raises as the method does.
class List
  include Enumerable
  def initialize(*items) = @items = items
  def each
    @items.each { |x| yield x }
    self
  end

  def first(*n) = super
  def take(*n) = super(*n)
  def drop(n, *rest) = super
  def inject(*args, &block) = super
  def reduce(*args, &block) = super(*args, &block)
  def count(*args, &block) = super
  def min_by(*args, &block) = super
  def map(*args, &block) = super
  def min(*args) = super
  def sum(*args, &block) = super
  def include?(*args) = super
  def each_slice(*args, &block) = super
  def each_with_object(*args, &block) = super
  def sort_by(*args, &block) = super
  def any?(*args) = super
  def group_by(*, &) = super
  def partition(...) = super
  def twice(*args) = [first(*args), first(*args)]
end

# a module between the class and Enumerable, and a subclass
module Loud
  include Enumerable
  def first(*n) = [:loud, super]
end
class Through
  include Loud
  def each
    yield 1
    yield 2
  end
end
class Sub < List
  def first(*n) = [:sub, super]
end

def show(label)
  puts "#{label}: #{yield.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

list = List.new(3, 1, 2)
show("first") { list.first }
show("first(2)") { list.first(2) }
show("first(1, 2)") { list.first(1, 2) }
show("take") { list.take }
show("take(1)") { list.take(1) }
show("drop(1)") { list.drop(1) }
show("drop(1, 2)") { list.drop(1, 2) }
show("inject block") { list.inject { |a, b| a * 10 + b } }
show("inject(0) block") { list.inject(0) { |a, b| a * 10 + b } }
show("inject(:+)") { list.inject(:+) }
show("inject(10, :+)") { list.inject(10, :+) }
show("reduce(1) block") { list.reduce(1) { |a, b| a * b } }
show("count") { list.count }
show("count(1)") { list.count(1) }
show("count block") { list.count { |x| x > 1 } }
show("min_by") { list.min_by { |x| x } }
show("min_by(2)") { list.min_by(2) { |x| -x } }
show("map") { list.map { |x| x * 2 } }
show("map(1)") { list.map(1) { |x| x } }
show("min") { list.min }
show("min(2)") { list.min(2) }
show("sum") { list.sum }
show("sum(0.5)") { list.sum(0.5) }
show("sum block") { list.sum { |x| x * 2 } }
show("include?") { [list.include?(1), list.include?(9)] }
show("each_slice") { out = []; list.each_slice(2) { |x| out << x }; out }
show("each_with_object") { list.each_with_object([]) { |x, out| out << x } }
show("sort_by") { list.sort_by { |x| x } }
show("any?") { list.any? }
show("any?(pattern)") { list.any?(2..3) }
show("group_by") { list.group_by { |x| x.odd? } }
show("partition") { list.partition { |x| x > 1 } }
show("twice") { list.twice(1) }
show("module") { [Through.new.first, Through.new.first(1)] }
show("subclass") { [Sub.new(5, 6).first, Sub.new(5, 6).first(1)] }
show("boxed") { [list, 1].first.first(2) }
