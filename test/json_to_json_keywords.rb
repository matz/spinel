# `x.to_json(key: v)` with json required: a program's own to_json that takes
# keywords is called with them, as in CRuby. Passed on through
# JSON.__to_json_call's *args they arrived as one positional Hash and the
# call raised ArgumentError.
require "json"

class Map
  def to_json(resolver: nil)
    "{\"resolver\":#{resolver.inspect}}"
  end
end

class Plain
  def to_json(*args)
    "plain#{args.size}"
  end
end

puts Map.new.to_json(resolver: "r")
puts Map.new.to_json
puts Plain.new.to_json(indent: "  ")
puts({ "a" => 1 }.to_json)
puts({ "a" => [1] }.to_json(space: " "))
puts JSON.generate([1, "b"])
