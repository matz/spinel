# JSON::Fragment (json 2.10): pre-rendered JSON text written into the
# document as it is, by the C walk, the State walk (strict too) and dump.
require "json"

f = JSON::Fragment.new(" 42")
puts JSON.generate({ number: f })
puts JSON.generate({ number: f }, strict: true)
puts JSON.generate([JSON::Fragment.new("[1, 2]"), 3])
puts JSON.pretty_generate({ "a" => [JSON::Fragment.new("{}")] })
puts JSON.dump({ a: JSON::Fragment.new("true") })
puts JSON::Coder.new.dump([JSON::Fragment.new("null")])
p f.json
p f.to_json
p JSON::Fragment.new("1") == JSON::Fragment.new("1")
begin
  JSON::Fragment.new(1)
rescue TypeError => e
  p e.message
end
