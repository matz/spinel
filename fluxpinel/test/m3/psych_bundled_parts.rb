# `spinel run` loads the Psych node/event API and scalar scanner with
# require "psych", as the compiler does when the program names them.
require "psych"

puts [defined?(Psych::TreeBuilder), defined?(Psych::Parser), defined?(Psych::Nodes), defined?(Psych::Handler)].inspect
puts [defined?(Psych.parse), defined?(Psych.parse_stream), defined?(Psych.parse_file)].inspect

class EventLog < Psych::Handler
  attr_reader :events

  def initialize
    @events = []
  end

  def start_document(version, tag_directives, implicit)
    @events << [:start_document, implicit]
  end

  def scalar(value, anchor, tag, plain, quoted, style)
    @events << [:scalar, value, plain]
  end

  def end_document(implicit)
    @events << [:end_document, implicit]
  end
end

doc = Psych.parse("name: skill\ntags: [a, b]\n")
puts [doc.class, doc.root.class, doc.root.children.map(&:class)].inspect
puts doc.root.children.select(&:scalar?).map(&:value).inspect
stream = Psych.parse_stream("one\n---\ntwo\n")
puts stream.children.map { |d| d.root.scalar? ? d.root.value : d.root.class }.inspect

log = EventLog.new
Psych::Parser.new(log).parse("k: v\n")
puts log.events.inspect

scanner = Psych::ScalarScanner.new(Psych::ClassLoader.new)
date = scanner.tokenize("2024-01-02")
puts [scanner.tokenize("yes"), scanner.tokenize("42"), scanner.tokenize("1.5"), scanner.tokenize("text"), date.class, date.to_s].inspect

puts Psych.safe_load("a: 1\nb: [two, 3]\n").inspect
puts Psych.dump({ "a" => [1, 2] })

puts [require("psych"), require("psych"), require("psych.rb"), require("yaml"), require("yaml"), require("psych")].inspect
puts [defined?(YAML::TreeBuilder), defined?(YAML.parse), YAML::Parser == Psych::Parser].inspect
