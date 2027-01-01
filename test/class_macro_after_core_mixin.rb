# A class macro in a class that mixed in Comparable or Enumerable before the call.
class Version
  include Comparable
  attr_reader :num
  def initialize(num) = @num = num
  def <=>(other) = num <=> other.num
  def self.known(name, num)
    const_set(name.to_s.upcase, num)
    define_method("#{name}?") { self == Version.new(num) }
    define_method("past_#{name}?") { self > Version.new(num) }
  end
  known :stable, 3
  known :old, 1
end
v = Version.new(3)
p v.stable?, v.old?, v.past_old?, v.past_stable?, Version::OLD
p v.clamp(Version.new(4), Version.new(5)).num

class List
  include Enumerable
  def initialize(*items) = @items = items
  def each(&block) = @items.each(&block)
  def self.sorted_by(*names)
    names.each { |n| define_method("by_#{n}") { [n, sort_by { |x| x.to_s }] } }
  end
  sorted_by :size, :to_s
end
p List.new("ccc", "b", "aa").by_size, List.new(3, 1, 2).by_to_s

# extend, two modules in one call, and a subclass
class Registry
  extend Enumerable
  def self.each(&block) = @all.each(&block)
  def self.entry(name)
    (@all ||= []) << name
    define_method("#{name}?") { Registry.first(2) }
  end
  entry :one
  entry :two
end
p Registry.map(&:to_s), Registry.new.two?

class Both
  include Comparable, Enumerable
  def self.flag(name) = define_method("#{name}?") { true }
end
class Below < Both
  include Kernel
  flag :low
end
p Below.new.low?, Below.include?(Comparable), Below.instance_methods(false)

# a hook of the module's own runs first
module Marks
  def self.included(base) = base.instance_variable_set(:@mark, :marked)
end
class Marked
  include Comparable
  include Marks
  def self.flag(name) = define_method("#{name}_#{@mark}") { true }
  flag :x
end
p Marked.instance_methods(false)
