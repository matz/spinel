# JSON::VERSION names the ruby/json release the package follows, for a
# library that reads it to choose a code path (a web framework's encoder
# asks `defined?(::JSON::Coder) && JSON::VERSION >= "2.15.2"`); it was not
# defined. JSON::Fragment.new's TypeError spells CRuby's message, with no
# leading blank.
require "json"
puts JSON::VERSION.match?(/\A\d+\.\d+\.\d+\z/)
puts JSON::VERSION.split(".").map(&:to_i) <=> [2, 15, 2]
puts(defined?(::JSON::Coder) ? "coder" : "no coder")
begin
  JSON::Fragment.new(1)
rescue TypeError => e
  puts "TypeError: #{e.message.strip}"
end
