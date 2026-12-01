# JSON.parse with no options, or only options the C parser takes as flags,
# runs on its own entry (desugar_json_parse_core), answering the same as the
# full path; a call with a Loader option (object_class, create_additions,
# on_load, ...) keeps the full path.
require "json"
p JSON.parse('{"a":[1,2.5,null,true]}')
p ::JSON.parse('[1]')
p JSON.parse('{"a":1}', symbolize_names: true)
p JSON.parse('[NaN, 1,]', allow_nan: true, allow_trailing_comma: true)
p JSON.parse('{"a":1,"a":2}', allow_duplicate_key: true)
flag = [true].first
p JSON.parse('{"k":{"j":1}}', symbolize_names: flag, freeze: false)
class Src
  def to_str = '{"via":"to_str"}'
end
p JSON.parse(Src.new)
begin
  JSON.parse(42)
rescue TypeError => e
  p e.message
end
begin
  JSON.parse('[[[1]]]', max_nesting: 2)
rescue JSON::NestingError => e
  p e.message
end
begin
  JSON.parse('{')
rescue JSON::ParserError => e
  p e.class
end
p JSON.parse('[[[1]]]', max_nesting: false)
class Bag < Hash; end
p JSON.parse('{"a":{"b":1}}', object_class: Bag)["a"].class
p JSON.parse('[1,[2]]', on_load: ->(v) { v.is_a?(Integer) ? v * 10 : v })
opts = { symbolize_names: true }
p JSON.parse('{"x":1}', opts)
p JSON.parse('{"x":1}', **opts)
