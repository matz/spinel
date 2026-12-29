# A block call on a value that may be a delegator: the copies the compiler
# makes of the call read the receiver from a copy too, which had no classes
# noted. `map` then answered [] where the program has a class including
# Enumerable, and `select` was the private Kernel#select.
require "delegate"

class List < SimpleDelegator
end

class Holder
  attr_reader :value

  def initialize(value) = @value = value
end

def report(t)
  puts t.map { |x| x.to_s }.inspect
  puts t.select { |x| x == 2 }.inspect
  puts t.reject { |x| x == 2 }.inspect
  puts t.any? { |x| x == 2 }
  puts t.first.inspect
  puts t.each_with_index.map { |x, i| i }.inspect
  puts t.sort_by { |x| -x }.inspect
end

[Holder.new(List.new([1, 2])), Holder.new([1, 2])].each { |h| report(h.value) }
