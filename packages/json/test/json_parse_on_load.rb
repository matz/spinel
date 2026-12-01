# JSON.parse(on_load:) calls the callback on every value once its children
# are built, innermost first (each key ahead of its value), and the answer takes the
# value's place (json.rb's Loader#walk).
require "json"

seen = []
p JSON.parse('[1,{"n":2,"s":"x"},null,true,1.5]', on_load: ->(v) { seen << v.class.to_s; v })
p seen
p JSON.parse('[1,[2,[3]]]', on_load: proc { |v| v.is_a?(Integer) ? v * 10 : v })
p JSON.parse('{"a":{"b":1}}', on_load: ->(v) { v.is_a?(Hash) ? v.size : v })
p JSON.parse('[]', on_load: nil)
p JSON.parse('{"x":1,"x":2}', on_load: ->(v) { v }, allow_duplicate_key: true)
begin
  JSON.parse('[1.0]', on_load: ->(v) { raise ArgumentError, "no floats" if v.is_a?(Float); v })
rescue ArgumentError => e
  puts e.message
end
