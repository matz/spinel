# A block can call a module method or an Enumerable method on the same receiver variable.
module Tags
  def self.find(*names)
    names.each { |n| yield n }
    [:find, yield(:tag)]
  end
  def self.any? = [:any, yield(1)]
  def self.all? = [:all, yield(2)]
  def self.count(x = 0) = [:count, x, yield(3)]
  def self.partition = [:partition, yield(4)]
  def self.flat_map = [:flat_map, yield(5)]
  def self.min_by = [:min_by, yield(6)]
  def self.inject(seed = nil) = [:inject, yield(7, 8)]
  def self.each_with_index = [:ewi, yield(9, 10)]
end
module Bare
end

def find_in(x) = x.find { |c| c.to_s.size > 1 }
def any_in(x) = x.any? { |c| c.to_s.size > 1 }
def all_in(x) = x.all? { |c| c.to_s.size > 0 }
def count_in(x) = x.count { |c| c.to_s.size > 1 }
def partition_in(x) = x.partition { |c| c.to_s.size > 1 }
def flat_in(x) = x.flat_map { |c| [c, c] }
def min_in(x) = x.min_by { |c| -c }
def inject_in(x) = x.inject { |a, b| a + b }

[Tags, [1, 22, 3]].each do |x|
  p find_in(x), any_in(x), all_in(x), count_in(x), partition_in(x), flat_in(x), min_in(x), inject_in(x)
  seen = []
  x.each_with_index { |v, i| seen << [v, i] }
  p seen
  puts "yes" if any_in(x)
end

# A break leaves the module's method too.
def first_big(x)
  x.find { |c| break :stopped if c == :tag; c.to_s.size > 1 }
end
p first_big(Tags), first_big([1, 22])

begin
  [Bare, Tags].each { |x| p find_in(x) }
rescue NoMethodError => e
  puts e.message
end
