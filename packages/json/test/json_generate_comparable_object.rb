# Comparable#== can return true for both booleans. JSON::Coder should call its block.
require "json"

class Scopes
  include Comparable
  include Enumerable

  def <=>(_other) = 0
  def each(&block) = %w[read write].each(&block)
  def to_s = "scopes"
end

s = Scopes.new
puts JSON.generate(s)
puts JSON.generate([s, true, false, nil])
puts JSON.generate({ "a" => s })
puts JSON.pretty_generate([s])
coder = JSON::Coder.new { |value, _is_key| value.to_a }
puts coder.dump(s)
puts coder.dump({ "a" => [s] })
