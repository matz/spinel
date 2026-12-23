# A class method whose &key a block of its body passes on, called from another
# method of the same module or class: with no receiver, through self, from a
# subclass and with no block.
require "json"

class Query
  attr_reader :terms

  def initialize(terms)
    @terms = terms
  end
end

module App
  module_function

  def group(names, query, &key)
    query.terms.map { |_t| names.to_set(&key) }.first.to_a
  end

  def bare
    group(["a/x", "b/y"], Query.new(["x"])) { |n| n[0] }
  end

  def through_self
    self.group(["a/x", "b/y"], Query.new(["x"])) { |n| n[2] }
  end

  def captured(i)
    group(["a/x", "b/y"], Query.new(["x"])) { |n| n[i] + i.to_s }
  end

  def none
    group(["a/x", "b/y"], Query.new(["x"]))
  end
end

class Base
  def self.pick(names, query, &key)
    query.terms.map { |_t| [name, names.map(&key)] }.first
  end

  def self.run
    pick(["p", "q"], Query.new([1])) { |n| n * 2 }
  end
end

class Sub < Base
  def self.other
    pick(["r"], Query.new([1])) { |n| n + "!" }
  end
end

p App.bare
p App.through_self
p App.captured(1)
p App.none
p Base.run
p Sub.run
p Sub.other
