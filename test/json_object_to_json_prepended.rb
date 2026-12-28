# A module with a to_json of any answer, prepended to Object and to core
# classes, whose super is json's own: a State goes on to json, and any other
# argument to the module's answer, for a plain object too.
require "json"

module Enc
  def to_json(options = nil)
    if options.is_a?(::JSON::State)
      super(options)
    else
      options == 0 ? 5 : "enc:#{self}"
    end
  end
end

class Object
  prepend Enc
end

class Array
  prepend Enc
end

class String
  prepend Enc
end

class Integer
  prepend Enc
end

class Node
  def to_json(state = nil) = "<node>"
end

class Route
  def to_json(*args) = "[route]"
end

class Plain
  def to_s = "plain"
end

xs = [Node.new, Route.new, Plain.new, 3, "s", [1, 2]]
xs.first(3).each { |x| puts x.to_json(1) }
xs.each { |x| puts x.to_json(JSON::State.new) }
puts JSON.generate(xs)
puts JSON.generate({ "a" => Plain.new, "b" => [Node.new, 1.5, nil] })
