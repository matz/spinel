# The nodes and events of an empty node that a second anchor, a second tag or an alias leaves, and of %TAG handles
require "psych"
class Events < Psych::Handler
  def event_location(sl, sc, el, ec) = @at = "#{sl}:#{sc}-#{el}:#{ec}"
  def start_document(version, tag_directives, implicit) = puts("doc #{tag_directives.inspect} #{implicit} #{@at}")
  def scalar(value, anchor, tag, plain, quoted, style) = puts("val #{value.inspect} #{anchor.inspect} #{tag.inspect} #{plain} #{quoted} #{style} #{@at}")
end
[
  "&a &b x", "!a !b x", "&a\n&b x", "&a !t &b x", "!t &a !u x", "&a\n!t &b x", "!t\n&a &b x", "!e\n!f &a x",
  "!e\n&a !f x", "--- &a &b `", "&a *b", "&a\n*b", "&é &b x", "!!str%21 &a &b",
  "%TAG !e! tag:example.com,2000:%21\n---\n!e!x%41 &a &b", "%TAG ! tag:p:\n--- !x 1",
].each do |s|
  puts s.inspect
  begin
    Psych::Parser.new(Events.new).parse(s)
  rescue Psych::SyntaxError => e
    puts e.message
  end
  begin
    d = Psych.parse(s)
    n = d.root
    puts "#{d.tag_directives.inspect} #{n.anchor.inspect} #{n.tag.inspect} #{n.start_line}:#{n.start_column}-#{n.end_line}:#{n.end_column}"
  rescue Psych::SyntaxError => e
    puts e.message
  end
end
