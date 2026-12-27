# warn with a category not known to be a Symbol at compile time, to the
# ordinary $stderr or a StringIO.
require "stringio"
def text
  old = $stderr
  $stderr = StringIO.new
  yield
  $stderr.string
ensure
  $stderr = old
end
def pick(i) = [:deprecated, :experimental, nil, "experimental", :nope, 3, "a\0b", true, [1]][i]
p text { warn("off", category: pick(0)) }
p text { warn("on", category: pick(1)) }
p text { warn("none", category: pick(2)) }
p text { warn("string", category: pick(3)) }
[4, 5, 6, 7, 8].each do |i|
  p text { warn("bad", category: pick(i)) }
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
Warning[:deprecated] = true
p text { warn("turned on", category: pick(0)) }
p text { warn("a", "b", category: pick(1), uplevel: 0) }.sub(/\A.*?: warning/, "warning")
p text { warn("nil literal", category: nil) }
p text { warn("string literal", category: "deprecated") }
opts = { category: :experimental }
p text { warn("from a hash", category: opts[:category]) }
Warning[:experimental] = false
p text { warn("off now", category: opts[:category]) }
p text { warn("off now", category: "experimental") }
# the messages run first, then the category, then the text is written
Warning[:experimental] = true
def msg(s) = (puts "msg #{s}"; s)
def cat(v) = (puts "cat"; v)
[:experimental, :nope, 3, nil].each do |c|
  p text { warn(msg("a"), msg("b"), category: cat([c].first)) }
rescue ArgumentError, TypeError => e
  puts e.message
end
sym = :nope
begin
  warn(msg("typed"), category: sym)
rescue ArgumentError => e
  puts e.message
end
begin
  warn(msg("up"), msg("two"), uplevel: 0, category: cat([:nope].first))
rescue ArgumentError => e
  puts e.message
end
p text { warn(*[msg("s"), msg("t")], msg("u"), category: cat([:experimental].first)) }
p text { warn(msg("m"), category: [:x, :experimental].map { |x| puts "in block"; x }.last) }
p text { warn([], category: cat([:experimental].first)) }
p text { warn(category: cat([:experimental].first)) }
def change(a) = (a[0] = "new"; ["tail"])
list = ["old"]
cat = :experimental
p text { warn(*list, *change(list), category: cat) }
list = ["old"]
p text { warn(list, *change(list), category: cat) }
p text { warn(*nil, *[], category: cat) }
nul = "deprecated\0x".to_sym
begin
  warn("nul", category: nul)
rescue ArgumentError => e
  puts e.message
end
begin
  warn(msg("literal nul"), category: :"deprecated\0x")
rescue ArgumentError => e
  puts e.message
end
def later = (puts "later"; {})
begin
  warn(msg("a"), category: cat([3].first), **later)
rescue TypeError => e
  puts e.message
end
# of a repeated keyword the last value counts
Warning[:deprecated] = false
none = [nil, 3].first
three = [3, nil].first
p text { warn("last nil", category: :deprecated, category: none) }
p text { warn("last off", category: three, category: :deprecated) }
p text { warn("not foo", category: :foo, category: none) }
$stderr = $stdout
warn(msg("to stdout"), ["x", ["y"]], category: cat([:experimental].first))
