# A %TAG handle stands for its prefix, and a document marker ends the node
# that a second anchor or tag stopped at.
require "yaml"

def load_text(s)
  r = begin
    YAML.load(s, aliases: true).inspect
  rescue Psych::SyntaxError => e
    e.message
  end
  puts "#{s.inspect} #{r}"
end

t = "tag:yaml.org,2002:"
["!e!", "!!", "!"].each do |h|
  d = "%TAG #{h} #{t}\n---\n"
  ["#{h}str 12", "#{h}int '12'", "[#{h}str 12, #{h}str true]", "{#{h}str 1: #{h}str null}", "&a #{h}str |\n  12", "#{h}seq [1]"].each { |b| load_text(d + b) }
end
[
  "%TAG ! !\n--- !str 12", "%TAG !y! #{t}\n%TAG !z! !\n---\n[!y!str 1, !z!str 2]", "%TAG !r! !ruby/\n--- !r!sym x",
  "%TAG !e! tag:example.com,2000:\n--- !e!x 12", "%TAG !e! tag:yaml.org,2002:s\n--- !e!tr 12", "%TAG !e! #{t}\n--- !<!e!str> 12",
  "%TAG !e! #{t}\n--- !f!str 12", "--- !e!str 12", "%TAG !e! tag:yaml.org%2C2002:\n--- !e!str 1", "!!%73tr 1",
  "%TAG !e! a:\n%TAG !e! b:\n--- 1", "%TAG !e! #{t} # c\n--- !e!str 1",
].each { |s| load_text(s) }

["---", "...", "----", "---x", "--- # c"].each do |m|
  ["&a &b [x\n%s\nz:,]", "!a !b [x\n%s\nz:,]", "&a &b [x\r\n%s\r\nz:,]", "&a &b x\n%s\nz:,", "[x\n%s\n]"].each { |f| load_text(f % m) }
end
["\"a\n---\"", "'a\n...'", "\"a\n --- b\"", "\"a\n---x\"", "&a &b \"x\n---\ny\""].each { |s| load_text(s) }

["%TAG !e! #{t}\n--- !e!str 1\n...\n%TAG !e! !\n--- !e!str 2", "%TAG !e! #{t}\n--- !e!str 12\n--- !e!str 13"].each do |s|
  r = begin
    YAML.load_stream(s).inspect
  rescue Psych::SyntaxError => e
    e.message
  end
  puts "stream #{s.inspect} #{r}"
end

# the prefix's percent escapes are whole by themselves
[
  ["%7", "3tr 12"], ["%", "73tr 12"], ["%73", "tr 12"], ["%7g", "str 1"], ["%C3", "%A9 1"], ["%C3", "x 1"], ["%A9", "x 1"],
  ["%C3%A9", "x 1"], ["%73%74", "r 1"], ["", "s%7 1"], ["", "str%00x 1"], ["str%00", "x 1"],
].each { |prefix, tail| load_text("%TAG !e! #{t}#{prefix}\n--- !e!#{tail}") }
["&a &b\n%TAG !e! %7", "&a &b\n%TAG !e!", "%TAG !e! #{t}%7\n--- 1", "%TAG !e!  # c\n--- 1"].each do |s|
  r = begin
    YAML.load(s).inspect
  rescue Psych::SyntaxError => e
    e.class
  end
  puts "#{s.inspect} #{r}"
end
