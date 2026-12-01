# JSON::Parser::Config (json 2.10): options read once, any number of
# sources parsed with them; JSON.parser / JSON.state / JSON.generator name
# the classes the module uses.
require "json"

c = JSON::Parser::Config.new(symbolize_names: true)
p c.parse('{"a": [1]}')
p c.parse("[2]")
p JSON::Parser::Config.new(allow_trailing_comma: true).parse("[1,]")
p JSON::Parser::Config.new({}).parse("3")
frozen = JSON::Parser::Config.new({}).freeze
p frozen.parse('{"b": true}')
begin
  frozen.send(:initialize, {})
rescue FrozenError
  p :frozen_error
end
begin
  JSON::Parser::Config.new({}).parse(nil)
rescue TypeError => e
  p e.message
end
begin
  JSON::Parser::Config.new({}).parse("[")
rescue JSON::ParserError
  p :parser_error
end

p JSON.state == JSON::State
s = JSON.state.new(indent: "  ")
p s.indent
puts JSON.state.new(space: " ").generate({ "a" => 1 })
p JSON.parser.new("[4]").parse
p JSON.generator.is_a?(Module)
