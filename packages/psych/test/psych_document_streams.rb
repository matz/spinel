# A stream of several documents: Psych.load_stream and safe_load_stream read
# each one, with a block or as an Array, and Psych.dump_stream writes them.
# A source that is neither a String nor an IO is a TypeError.
require "psych"
require "stringio"

src = "--- 1\n--- [a, b]\n---\nk: v\n"
p Psych.load_stream(src)
Psych.load_stream(src) { |doc| p doc }
p Psych.load_stream("")
p Psych.load_stream("# none\n", fallback: :none)
p Psych.load_stream("a: 1\n...\n---\nb: 2\n...\n...\n--- {c: 3}\n", symbolize_names: true)
p Psych.load_stream("---\n---\n--- ~\n--- ''\n")
p Psych.load_stream("--- &x [1]\n---\n- &x 2\n- *x\n")
p Psych.load_stream("- a\n", freeze: true).first.frozen?
p Psych.load_stream(StringIO.new("--- a\n--- b\n"))
p Psych.load_stream("%YAML 1.1\n--- a\n...\n%YAML 1.1\n--- b\n")
p Psych.load_stream("--- |\n  text\n--- >\n  more\n  text\n")

p Psych.safe_load_stream("--- 1\n--- {a: b}\n")
Psych.safe_load_stream("--- 1\n--- 2\n") { |doc| p doc }
p Psych.safe_load_stream("")

def try
  p yield
rescue Psych::Exception, TypeError => e
  puts "#{e.class}: #{e.message}"
end

try { Psych.safe_load_stream("--- 1\n--- :a\n") }
try { Psych.safe_load_stream("--- 1\n--- :a\n", permitted_classes: [Symbol]) }
try { Psych.safe_load_stream("- &x 1\n- *x\n") }
try { Psych.load_stream("--- 1\n--- [\n") }
try { Psych.load_stream("a: 1\n...\nb: 2\n") }
try { Psych.load(nil) }
try { Psych.load(12) }
try { Psych.safe_load(:sym) }
try { Psych.load_stream(nil) }

puts Psych.dump_stream(1, [2, "x"], { "a" => nil }, "s")
puts Psych.dump_stream("kept\n\n", "next")
puts Psych.dump_stream([], {})
pair = ["a", 1]
puts Psych.dump_stream(*pair)
p Psych.load_stream(Psych.dump_stream(1, "two", [3]))
p Psych.libyaml_version
