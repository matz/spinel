# bm_json_parse's document through the json library (the package's C parser
# under its Ruby API) rather than a parser written in Ruby
require "json"

json = '{"name": "spinel", "version": 1, "features": ["aot", "gc", "fiber"], "fast": true}'
puts JSON.parse(json).size

json2 = '[1, 2, [3, 4, [5]], "hello", null, true, false]'
puts JSON.parse(json2).size

i = 0
n = 0
while i < 100_000
  n += JSON.parse(json).size
  i += 1
end
puts n
