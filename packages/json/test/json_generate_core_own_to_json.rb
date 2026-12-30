# A program with a #to_json of its own, by an alias or a define_method a
# macro runs too, keeps JSON.generate's full path: the method is passed a
# State at the value's depth.
require "json"
module Writes
  def writes(name) = define_method("to_#{name}") { |*a| "[#{a.size},#{a[0].depth}]" }
end
class Made
  extend Writes
  writes :json
end
class Aliased
  def text(*a) = "[#{a.size},#{a[0].depth}]"
  alias to_json text
end
puts JSON.generate([Made.new, { "a" => Aliased.new }])
