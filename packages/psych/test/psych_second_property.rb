# A YAML node has one anchor and one tag: a second one leaves the node empty, and what follows is an error or not read
require "yaml"
def load_text(s)
  r = begin
    YAML.load(s, aliases: true).inspect
  rescue Psych::SyntaxError => e
    e.message
  end
  puts "#{s.inspect} #{r}"
end
[
  "&a &b x", "!a !b x", "&a !b x", "!a &b x", "&a\n&b x", "&a !t &b k: v", "&a\n&b k: v", "&a &b", "&a &b {",
  "- &a &b x", "- &a &b x\n- z", "- &a\n  &b k: v", "k: &a &b x", "k: &a &b x\nj: z", "k: &a !t x\nj: *a",
  "[&a &b x]", "[!a !b x]", "[&a\n&b x]", "[&a !b x, *a]", "{k: &a &b x}", "{k: !a !b x}",
  "!! x", "!!", "!e! x", "[!! x]", "k: !! x", "&a\n&b !! {", "! x", "!!str 1", "[!!str 1]", "!<t> x",
  "&a &b: }z\n", "!!seq !!map \": ?y\n", "!!seq !t:\n  `b\n", "&a &b: x", "&a &b x: y", "&a &b x\n`b", "&a &b `", "&a &b x `",
  "&a &b \"x\" y", "&a &b \"x", "&a &b [x: y]", "&a &b [x]: y", "&a &b {`", "&a &b |x", "&a &b |\n  x\n`", "&a &b # `",
  "&a &b # x\n\n`b", "&a &b - x", "&a &b ? x", "&a &b *c", "&a &b *c: x", "&a &b *c `", "&a &b &", "&a &b !<x", "&a\n&b `",
  "&a\n&b x\n`", "&a\n\n&b # c\n`", "&a &b\n@", "&a &b\n%x", "&a &b\n---\n`", "--- &a &b `", "--- &a &b: x", "&a &b\n'x",
  "&a &b x #\n`", "&a &b ::", "&a &b :x", "!a !b x: y", "- &a &b `", "- &a &b: x", "k: &a &b: x", "k: &a &b `",
  "&a - x", "! - x", "k: &a - x", "[! - x]", "&a\n- x", "- &a\n  - x\n- *a",
].each { |s| load_text(s) }
[
  "a: 1\n&b &c d: 2", "a: 1\n!t1 !t2 d: 2", "a: 1\n&b &c: 2", "a: 1\n!t%zz d: 2", "a: 1\n&b - x",
  "[!a !b, 2]", "[!a !b]", "&a &b |+-", "[&b 1, &a *b]", "[&b 1, !a *b]", "[&a &]", "[!a !!]", "[&a !<x]", "[&a *b]", "[&a *]",
  "k: !t%zz x", "k: &a !<x", "k: !t, x", "k: !t] x", "!<foo", "- &a !<x", "[!<foo]", "!<foo bar> x", "!<> x",
  "[!<foo>[1]]", "[!t%zz x]", "[!t[1]]", "[!t, x]", "- &a\n  &b x", "k: &a\n  &b x",
  "&a !e!x &b\n# %TAG", "%TAG !f! tag:example.com,2000:\n---\n!e!x &a &b", "!e!x\n&a &b", "!e!x\n!e!y",
  "&a\n!e!x &b", "%TAG !e! tag:example.com,2000:\n---\n!e!x &a &b",
  "&a &b |0\n  x", "&a &b >0\n  x", "&a &b |\n\tx", "&a &b [x:, `]",
  "&a\n&b !!str !t2", "&a\n&b !!str &c", "&a\n!!str &b !t2", "&a\n&b !e!x", "&a\n&b !e!x &c",
  "!<foo\"bar> x", "!<foo`bar> x", "!<\"foo> x", "!<tag:example.com,2000:[foo]> x",
  "&a\n!e!x k: v", "- &a\n  !e!x k: v", "a: 1\n&b &c", "a: 1\n&b &c `", "a: 1\n!t !u\nx: 2",
].each { |s| load_text(s) }
["%TAG !e! tag:example.com,2000:\n---\n!e!x 1\n---\n!e!x 2", "&a &b\n---\n1", "&a &b\n", "&a\n&b", "!a !b\n", "&a\n---\n1"].each do |s|
  r = begin
    YAML.load_stream(s).inspect
  rescue Psych::SyntaxError => e
    e.message
  end
  puts "stream #{s.inspect} #{r}"
end
[
  '&a &b "x"#: y', "&a &b [x]#: y", "&a &b {x: y}#: y", "&a &b x#: y",
  "!%FF x", "[&a !%FF x]", "!<foo%80> x", "!%C3 x", "!%C3%28 x", "!%E2%82 x", "!%F0%9F%98%80 x",
  "!%C3%A9 x", "!%E2%82%AC x", "!%21 x", "[!!float - x]", "[!ruby/regexp - x]", "{x: !!float - x}",
].each { |s| load_text(s) }
["a", "é", "😀"].each do |ch|
  [600, 1018, 1019].each do |n|
    r = begin
      YAML.load("&a &b " + ch * n + ": v").inspect
    rescue Psych::SyntaxError => e
      e.message
    end
    puts "#{ch} * #{n} #{r}"
  end
end
# Overlong encodings, surrogates and code points beyond U+10FFFF pass the
# scanner: a parser reports the tag, and a load raises ArgumentError
class Tags < Psych::Handler
  attr_reader :seen
  def initialize = @seen = []
  def scalar(value, anchor, tag, plain, quoted, style) = @seen << tag.bytes.last(4)
end
["%C0%80", "%C1%BF", "%E0%80%80", "%ED%A0%80", "%F0%80%80%80", "%F4%90%80%80", "%F7%80%80%80"].each do |escaped|
  ["!a#{escaped} x", "!!str#{escaped} [1]", "!<a#{escaped}> x", "%TAG !e! a:#{escaped}\n--- !e!b x"].each do |s|
    begin
      p YAML.load(s)
    rescue ArgumentError => e
      puts "#{s.inspect} #{e.message}"
    end
  end
  t = Tags.new
  Psych::Parser.new(t).parse("!a#{escaped} x")
  p t.seen
  p YAML.load("%TAG !e! a:#{escaped}\n--- 1")
end
# what libyaml's scanner refuses, in a suffix, a verbatim tag and a prefix
["%F8%80%80%80", "%BF", "%E3%81", "%C3%C3"].each do |escaped|
  ["!a#{escaped} x", "!<a#{escaped}> x", "%TAG !e! a:#{escaped}\n--- 1"].each { |s| load_text(s) }
end
# In a collection the tokens left are an error before the tag reads the node
[
  "k: !!float !!str 1", "- !!float\n  !!str 1", "[!!float &a &b 1]", "{k: !!float !!str 1}", "[!!float *a]",
  "k: !!float\n  &a &b 1", "k: !ruby/regexp !!str 1",
].each { |s| load_text(s) }
# A plain scalar in a flow collection is one token over all its lines
[
  "&a &b [x\n@y]", "&a &b [x\ny\nz:,]", "- !!float &a &b [x\ny\nz:,]", "&a &b [x # c\n@y]", "&a &b [x\n # c\n@y]",
  "&a &b [x,\ny\nz:,]", "&a &b [x\ny:?]", "[x\ny:?]",
].each { |s| load_text(s) }
