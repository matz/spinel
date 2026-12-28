# The node API as a frontmatter reader uses it (the mcp gem's
# MCP::Skill::Frontmatter): a TreeBuilder subclass that bounds the depth, the
# stream's documents and their properties, a walk over the nodes, and
# ScalarScanner#tokenize on each plain scalar.
require "psych"

class BoundedTreeBuilder < Psych::TreeBuilder
  MAX_DEPTH = 3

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

def single_document(block)
  parser = Psych::Parser.new(BoundedTreeBuilder.new)
  parser.parse(block)
  stream = parser.handler.root
  documents = stream.children
  return "documents: #{documents.size}" unless documents.size == 1

  document = documents.first
  version = document.version
  ok = (version.nil? || version.empty?) && document.tag_directives.empty? &&
       document.implicit && document.implicit_end && document.root.is_a?(Psych::Nodes::Mapping)
  ok ? document : "not a plain mapping document"
rescue Psych::Exception => e
  "parse error: #{e.class}"
rescue ArgumentError => e
  e.message
end

def walk(root)
  scanner = Psych::ScalarScanner.new(Psych::ClassLoader.new)
  out = []
  stack = [[root, 1]]
  until stack.empty?
    node, depth = stack.pop
    out << "tag #{node.tag}" if node.respond_to?(:tag) && node.tag
    case node
    when Psych::Nodes::Scalar
      out << "#{'  ' * depth}#{node.value.inspect} plain=#{node.plain} #{scanner.tokenize(node.value).inspect if node.plain}"
    when Psych::Nodes::Sequence
      out << "#{'  ' * depth}seq #{node.children.size}"
      node.children.reverse_each { |child| stack.push([child, depth + 1]) }
    when Psych::Nodes::Mapping
      out << "#{'  ' * depth}map #{node.children.size / 2}"
      node.children.each_slice(2).to_a.reverse_each do |key, value|
        stack.push([value, depth + 1])
        stack.push([key, depth + 1])
      end
    else
      out << "#{'  ' * depth}#{node.class}"
    end
  end
  out
end

[
  "name: my-skill\ndescription: \"Does a thing\"\nmetadata:\n  version: 1.0\n  tags: [a, 'b']\nlicense: MIT\n",
  "a: 1\n---\nb: 2\n",
  "%YAML 1.1\n---\na: 1\n",
  "- a\n- b\n",
  "a: !!str 3\nb: yes\nc: ~\n",
  "a: [[[[1]]]]\n",
  "a: [1\n",
  "k: &x 1\nl: *x\n",
].each do |src|
  doc = single_document(src)
  if doc.is_a?(String)
    puts doc
  else
    puts walk(doc.root)
  end
  puts "--"
end

doc = Psych.parse("a: 1\nb: [x, y]\n")
p doc.class, doc.root.class, doc.root.children.map(&:class)
p [doc.start_line, doc.start_column, doc.end_line, doc.end_column]
p doc.root.children.map { |n| [n.start_line, n.start_column, n.end_line, n.end_column] }
p Psych.parse(""), Psych.parse("# only a comment\n")
p Psych.parse_stream("a\n--- b\n").children.map { |d| d.root.value }
Psych.parse_stream("x\n--- y\n...\n") { |d| p [d.root.value, d.implicit, d.implicit_end] }
s = Psych.parse_stream("'q': \"w\"\nr: |\n  lit\ns: >-\n  fold\n").children.first.root.children
p s.map { |n| [n.value, n.style, n.plain, n.quoted] }
p Psych::Nodes::Scalar::DOUBLE_QUOTED, Psych::Nodes::Sequence::FLOW, Psych::Parser::UTF8
m = Psych.parse("&a {k: !t v}").root
p [m.anchor, m.style, m.implicit], m.children.map { |n| [n.value, n.tag, n.plain] }
begin
  Psych.parse("a: [1\n")
rescue Psych::SyntaxError => e
  p e.class, e.line
end
