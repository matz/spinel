# Psych.dump and to_yaml follow the options that change the text:
# indentation:, line_width: (a longer String is folded), header:, version:
# and stringify_names:. safe_dump takes them too.
require "psych"

data = { "a" => { "b" => [1, [2, 3], { "c" => "x" }] }, "d" => ["l1\nl2\n", " lead\nx"] }
[2, 3, 4, 9, 1, 0, 10].each { |n| puts "# #{n}", Psych.dump(data, indentation: n) }
puts data.to_yaml(indentation: 4)

words = "one two  three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen"
quoted = "it's: " + words
[0, 3, 10, 20, 40, 200, -1].each do |n|
  puts "# #{n.inspect}"
  puts Psych.dump({ "w" => words, "q" => quoted, "s" => ["short", words + " "] }, line_width: n)
end
puts Psych.dump(["p1 is a long line\np2\n\np3 x", "a paragraph\n", "tail\n\n"], line_width: 12)
puts Psych.dump({ "a long mapping key" => "y", 12345 => 1234567890 }, line_width: 5)
begin
  Psych.dump(words, line_width: -2)
rescue ArgumentError => e
  puts e.message
end
begin
  Psych.dump(words, line_width: nil)
rescue TypeError => e
  puts e.message
end

puts Psych.dump({ "a" => 1 }, header: true)
puts Psych.dump([1], version: "1.2")
puts Psych.dump([1], version: [1, 1])

mixed = { a: 1, "b" => :c, d: { e: [{ f: 2 }] } }
puts Psych.dump(mixed, stringify_names: true)
puts mixed.to_yaml(stringify_names: true, indentation: 3)
puts Psych.safe_dump({ a: { b: "c" } }, stringify_names: true, line_width: 40)
begin
  Psych.safe_dump(mixed, stringify_names: true)
rescue Psych::DisallowedClass => e
  puts e.message
end
