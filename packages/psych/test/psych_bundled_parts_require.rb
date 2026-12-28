# The Psych node/event API and scalar scanner ride require "psych": a
# compiled program that names them gets the package's part files
# (sp_bundled_parts in src/spinel_parse.c), and the interpreter loads them
# with the package. Requiring yaml first reaches them through psych.
require "yaml"

puts [defined?(Psych), defined?(YAML), YAML.equal?(Psych)].inspect
puts [defined?(Psych::TreeBuilder), defined?(Psych::Parser), defined?(Psych::Nodes)].inspect
puts [defined?(Psych.parse), defined?(Psych.parse_stream)].inspect

doc = Psych.parse("name: skill\ntags: [a, b]\n")
puts doc.class
puts [doc.root.class, doc.root.children.map(&:class)].inspect
puts doc.root.children.select(&:scalar?).map(&:value).inspect
stream = Psych.parse_stream("one\n---\ntwo\n")
puts stream.children.map { |d| d.root.scalar? ? d.root.value : d.root.class }.inspect
parser = Psych::Parser.new(Psych::TreeBuilder.new)
parser.parse("k: v\n")
puts parser.handler.root.children.first.root.children.select(&:scalar?).map(&:value).inspect

scanner = Psych::ScalarScanner.new(Psych::ClassLoader.new)
puts [scanner.tokenize("yes"), scanner.tokenize("42"), scanner.tokenize("1.5"), scanner.tokenize("text")].inspect

puts Psych.safe_load("nested:\n  list: [1, two]\n").inspect
puts Psych.dump({ "a" => [1, 2] })

puts [require("yaml"), require("yaml"), require("psych"), require("psych.rb")].inspect
