# Core JSON.parse options routed to JSON.__parse_core without Parser/Loader:
# covers every C-flag option, source to_str conversion, and max_nesting
# conversion and bounds errors.
require "json"

class StrSource
  def to_str
    '{"via":"to_str"}'
  end
end

class IntNesting
  def to_int
    2
  end
end

p JSON.parse('{"a":1}')
p JSON.parse('{"a":1}', symbolize_names: true)
p JSON.parse('{"a":1}', symbolize_names: false)
p JSON.parse('{"a":1,"a":2}', allow_duplicate_key: true)
p JSON.parse('[NaN, Infinity, -Infinity]', allow_nan: true)
p JSON.parse('[1, 2,]', allow_trailing_comma: true)
p JSON.parse("[\"a\tb\"]", allow_control_characters: true)
p JSON.parse('[[[1]]]', max_nesting: false)
p JSON.parse('[[[1]]]', max_nesting: nil)
p JSON.parse('[[1]]', max_nesting: IntNesting.new)
p JSON.parse(StrSource.new)
p JSON.parse(StrSource.new, symbolize_names: true)

begin
  JSON.parse('{"a":1,"a":2}', allow_duplicate_key: false)
rescue JSON::ParserError => e
  puts "dup_false: #{e.class}"
end

begin
  JSON.parse('{"a":1,"a":2}', allow_duplicate_key: nil)
rescue JSON::ParserError => e
  puts "dup_nil: #{e.class}"
end

begin
  JSON.parse('[[[1]]]', max_nesting: IntNesting.new)
rescue JSON::NestingError => e
  puts "nesting_to_int: #{e.class}"
end

begin
  JSON.parse('[]', max_nesting: true)
rescue TypeError => e
  puts "nesting_true: #{e.message}"
end

begin
  JSON.parse('[]', max_nesting: 2147483648)
rescue RangeError => e
  puts "nesting_big: #{e.class}"
end

begin
  JSON.parse(nil)
rescue TypeError => e
  puts "src_nil: #{e.message}"
end

begin
  JSON.parse(true)
rescue TypeError => e
  puts "src_true: #{e.message}"
end

begin
  JSON.parse(false)
rescue TypeError => e
  puts "src_false: #{e.message}"
end
