# The error classes of json as constants of JSON, their ancestors, and a
# rescue by each of them; StringScanner::Error of strscan the same way.
require "json"
require "strscan"

p JSON::JSONError, JSON::ParserError, JSON::GeneratorError, JSON::NestingError
p JSON::NestingError.ancestors.take(5), JSON::GeneratorError.superclass
p JSON::ParserError.instance_of?(Class), JSON.const_defined?(:ParserError)

begin
  JSON.parse("{")
rescue JSON::ParserError => e
  p e.class, e.is_a?(JSON::JSONError)
end

begin
  JSON.generate(0.0 / 0)
rescue JSON::GeneratorError => e
  p e.class, e.message
end

begin
  JSON.generate([[[1]]], max_nesting: 2)
rescue JSON::NestingError => e
  p e.class, e.message
end

begin
  JSON.parse("[[1]]", max_nesting: 1)
rescue JSON::ParserError => e
  p e.class
end

def fail_json
  raise JSON::ParserError, "mine"
rescue JSON::JSONError => e
  [e.class, e.message]
end
p fail_json

p StringScanner::Error, StringScanner::Error.superclass
begin
  StringScanner.new("ab").unscan
rescue StringScanner::Error => e
  p e.class
end
