# A handler's nesting limit stops the parse as it reads, rather than after a
# whole document is built, and the event stream and node API still answer as
# Psych does. Also the value and node API on nesting up to the depth the
# recursive parser itself keeps.
require "psych"

class BoundedTreeBuilder < Psych::TreeBuilder
  MAX_DEPTH = 64

  def initialize
    super
    @depth = 0
  end

  def start_sequence(*)
    descend
    super
  end

  def start_mapping(*)
    descend
    super
  end

  def end_sequence
    @depth -= 1
    super
  end

  def end_mapping
    @depth -= 1
    super
  end

  private

  def descend
    @depth += 1
    raise ArgumentError, "too deep" if @depth > MAX_DEPTH
  end
end

class StoppingHandler < Psych::Handler
  MAX_DEPTH = 10

  attr_reader :events, :trace

  def initialize
    @events = 0
    @depth = 0
    @trace = []
  end

  def event_location(*)
    nil
  end

  def start_stream(encoding)
    @events += 1
    @trace << "stream"
  end

  def end_stream
    @events += 1
  end

  def start_document(version, tag_directives, implicit)
    @events += 1
    @trace << "document"
  end

  def end_document(implicit)
    @events += 1
  end

  def start_sequence(anchor, tag, implicit, style)
    enter("sequence")
  end

  def end_sequence
    @events += 1
    @depth -= 1
  end

  def start_mapping(anchor, tag, implicit, style)
    enter("mapping")
  end

  def end_mapping
    @events += 1
    @depth -= 1
  end

  def scalar(value, anchor, tag, plain, quoted, style)
    @events += 1
    @trace << "scalar:#{value}"
  end

  def alias(anchor)
    @events += 1
  end

  private

  def enter(kind)
    @events += 1
    @depth += 1
    @trace << "#{kind}:#{@depth}"
    raise ArgumentError, "stop at #{@depth}" if @depth > MAX_DEPTH
  end
end

class CountingHandler < Psych::Handler
  attr_reader :events, :max_depth

  def initialize
    @events = 0
    @depth = 0
    @max_depth = 0
  end

  def event_location(*)
    nil
  end

  def start_stream(encoding) = @events += 1
  def end_stream = @events += 1
  def start_document(version, tag_directives, implicit) = @events += 1
  def end_document(implicit) = @events += 1
  def start_sequence(anchor, tag, implicit, style) = descend
  def end_sequence = (@events += 1; @depth -= 1)
  def start_mapping(anchor, tag, implicit, style) = descend
  def end_mapping = (@events += 1; @depth -= 1)
  def scalar(value, anchor, tag, plain, quoted, style) = @events += 1
  def alias(anchor) = @events += 1

  private

  def descend
    @events += 1
    @depth += 1
    @max_depth = @depth if @depth > @max_depth
  end
end

class TraceHandler < Psych::Handler
  attr_reader :trace

  def initialize
    @trace = []
  end

  def event_location(*)
    nil
  end

  def start_stream(encoding) = @trace << "stream"
  def end_stream = @trace << "end_stream"
  def start_document(version, tag_directives, implicit) = @trace << "document:#{implicit}"
  def end_document(implicit) = @trace << "end_document:#{implicit}"
  def start_sequence(anchor, tag, implicit, style) = @trace << "seq:#{anchor.inspect}:#{tag.inspect}:#{implicit}:#{style}"
  def end_sequence = @trace << "end_seq"
  def start_mapping(anchor, tag, implicit, style) = @trace << "map:#{anchor.inspect}:#{tag.inspect}:#{implicit}:#{style}"
  def end_mapping = @trace << "end_map"
  def scalar(value, anchor, tag, plain, quoted, style) = @trace << "scalar:#{value.inspect}:#{anchor.inspect}:#{tag.inspect}:#{plain}:#{quoted}:#{style}"
  def alias(anchor) = @trace << "alias:#{anchor.inspect}"
end

def bounded(src)
  parser = Psych::Parser.new(BoundedTreeBuilder.new)
  parser.parse(src)
  "parsed docs=#{parser.handler.root.children.size}"
rescue ArgumentError => e
  "refused: #{e.message}"
rescue Exception => e
  "error: #{e.class}"
end

def stopping(src)
  h = StoppingHandler.new
  begin
    Psych::Parser.new(h).parse(src)
    result = "parsed"
  rescue ArgumentError => e
    result = "refused: #{e.message}"
  rescue Psych::SyntaxError => e
    result = "syntax: line #{e.line}"
  rescue Exception => e
    result = "error: #{e.class}"
  end
  "#{result} events=#{h.events} trace=#{h.trace.join(',')}"
end

def nested_seq(levels, leaf = "0")
  "x: #{"[" * levels}#{leaf}#{"]" * levels}\n"
end

def nested_map(levels)
  "x: #{"{a: " * levels}0#{"}" * levels}\n"
end

[62, 63, 64, 30000].each do |n|
  puts "seq #{n}: #{bounded(nested_seq(n))}"
end
[62, 63, 64, 30000].each do |n|
  puts "map #{n}: #{bounded(nested_map(n))}"
end

puts "stop seq 30000: #{stopping(nested_seq(30000))}"
puts "stop map 30000: #{stopping(nested_map(30000))}"
puts "stop malformed deep: #{stopping("x: #{"[" * 30000}0#{"}" * 30000} bad: [\n")}"
puts "stop malformed shallow: #{stopping("x: [1, [2\n")}"
puts "stop malformed first: #{stopping("[a:]")}"

[
  "x: 1\n",
  "[a: b]\n",
  "[[1]: 2]\n",
  "&a [1]: 2\n",
  "x: !t\n  a: 1\n",
  "a: !t [1, 2]\n",
  "[? a : b]\n",
].each do |src|
  h = TraceHandler.new
  Psych::Parser.new(h).parse(src)
  puts "trace #{src.inspect}: #{h.trace.join(' ')}"
end

src = nested_seq(500)
doc = Psych.parse(src)
node = doc.root.children[1]
seq_depth = 0
while node.is_a?(Psych::Nodes::Sequence)
  seq_depth += 1
  node = node.children.first
end
puts "parse 500: doc=#{doc.class} depth=#{seq_depth} leaf=#{node.value}"

value = Psych.safe_load(src)["x"]
depth = 0
while value.is_a?(Array)
  depth += 1
  value = value.first
end
puts "load 500: depth=#{depth} leaf=#{value}"

h = CountingHandler.new
Psych::Parser.new(h).parse(src)
puts "handler 500: events=#{h.events} max_depth=#{h.max_depth}"

begin
  Psych.parse("x: [1\n")
rescue Psych::SyntaxError => e
  puts "syntax: line #{e.line}"
end
