# As delegator_boxed_receiver_block_calls, in a program with a class that
# includes Enumerable: `map` on the delegator walked nothing and answered [].
require "delegate"

class List < SimpleDelegator
end

class Numbers
  include Enumerable

  def each
    yield 1
    yield 2
  end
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
report(Holder.new(Numbers.new).value)
