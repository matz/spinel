# frozen_string_literal: true
require_relative 'block_self'

# Reopening the module and defining an unrelated each_twice must preserve the C method’s block.
module CextBlockSelf
end

class Unrelated
  def each_twice = nil
end

# The block a C method calls runs with the self of the method that wrote it:
# a bare call in it is that object's, and an ivar its.
class Counter
  def initialize(step)
    @step = step
    @seen = []
  end

  def run
    CextBlockSelf.each_twice { |i| bump(i) }
  end

  def bump(i)
    @seen << i
    i * @step
  end

  attr_reader :seen
end

class Labeler
  def initialize(tag) = @tag = tag

  def run = CextBlockSelf.each_twice { |i| bump(i) }

  def bump(i) = "#{@tag}#{i}"
end

c = Counter.new(10)
p c.run
p c.seen
p Labeler.new("n").run
