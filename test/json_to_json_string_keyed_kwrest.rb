# A #to_json with a `**` rest that the program also hands String keys stays
# the one JSON calls for the object.
require "json"

class A
  def to_json(*a, **k) = [1, k.size].to_json
end
class B
  def to_json(**k) = "#{k.size}"
end
class C
  def to_json(...) = [3].to_json(...)
end

p A.new.to_json(**{ "s" => 1 })
p B.new.to_json(**{ "s" => 1, "t" => 2 })
begin
  JSON.generate([B.new])
rescue ArgumentError => e
  p e.message
end
p C.new.to_json(**{ 4 => 5 })
puts JSON.generate([A.new, C.new])
puts({ "a" => A.new, "c" => C.new }.to_json)
puts JSON.dump([A.new, C.new])

# a send by a run-time name hands its keywords to every method of the name
options = [{ on_load: :upcase }]
p options[0][:on_load].to_proc.call("q")
puts [A.new, C.new].to_json
