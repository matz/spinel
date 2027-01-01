# A program whose #to_json is an alias keeps JSON.generate's full path: the
# method is passed a State at the value's depth.
require "json"
class Aliased
  def text(*a) = "[#{a.size},#{a[0].depth}]"
  alias to_json text
end
puts JSON.generate([Aliased.new, { "a" => Aliased.new }])
