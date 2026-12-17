# An alias a reopened Hash or Array makes of its own method answers ahead of
# an Object (or Kernel) method of the alias's name

class Object
  def to_param
    to_s
  end
end

module Kernel
  def to_label = "kernel"
end

class Hash
  def to_query
    "q"
  end
  alias_method :to_param, :to_query
  alias to_label to_query
end

class Array
  alias orig_first first
  def first = "mine"
  def to_query = "a"
  alias to_param to_query
end

p({ 1 => 2 }.to_param)
p({ 1 => 2 }.to_label)
p [1].to_param, [1].orig_first, [1].first
p 5.to_param
p [1].to_label
