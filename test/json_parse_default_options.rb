# spinel: gc-stress
require "json"

class JsonSource
  def to_str
    '{"from":"to_str"}'
  end
end

p JSON.parse('{"key":[1,true,null]}')
p JSON.parse(+'{"key":["value"]}')
p JSON.parse(JsonSource.new)
p JSON.parse('{"key":[1]}', symbolize_names: true)
p JSON.parse('{"key":["value"]}', freeze: true)["key"][0].frozen?

begin
  JSON.parse('{"key":1,"key":2,"key":3}', allow_duplicate_key: false)
rescue JSON::ParserError => error
  puts error.class
end

begin
  JSON.parse('[[0]]', max_nesting: 1)
rescue JSON::NestingError => error
  puts error.class
end

begin
  JSON.parse('{"key":')
rescue JSON::ParserError => error
  puts error.class
end
