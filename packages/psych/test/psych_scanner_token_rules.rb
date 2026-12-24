# Psych.load reads the tokens libyaml reads: an indicator no scalar starts
# with, an empty flow entry, a bad directive or a control character is a
# SyntaxError at libyaml's position, and a flow collection as a key, a plain
# scalar over several lines of a flow and an adjacent `"a":1` are values.
require "psych"

[
  "a: @x", "a: `x", "- %x", "@a: 1", "a: ]", "- ,x", "[a, @b]", "{a: `b}", "[|x]",
  "[1,,2]", "[,]", "{a: 1,,}", "[- a]", "[: x]", "[:a]", "{a: :b}", "[x :a]", "[&x , b]", "{a: &x , b: !!str }", "[a:]", "{a:,b}",
  ": x", "- : x", "a: 1\n: x", "a: 1\n]: 2", "a: ? b", "a: *", "a: & b", "- *a.b",
  "%a", "%YAML 2.0\n---\na", "%YAML 1.1\na", "%YAML 1.2\n--- a", "... \n",
  "a: \u0001", "a: \"\u007f\"", "-\ta", "a:\tb", "a: b\n\tc: d", "a: |\n x\n\ty", "a: |0\n y",
  "a: \"\\q\"", "a: \"\\x1\"", "a: 1\nb", "a: \"x\" y", "- [1] y", "a\nb: 1", "a\n- b",
  "[a]: 1", "{a: 1}: y\nb: 2", "a: 1\n[b, c]: 2", "- [1]: y", "? - a\n: - b", "[? a : b]",
  "[a\n b,\n c d\n\n e]", "{a: b\n c}", "{a b\n c: 1}", "[\"a\":1, 'b':2]", "a: 'x'#c",
  "- &x\n- 1", "a: &x\n- 1", "a: &x k\n*x : 2", "  a: 1\nb: 2", "'a' 'b'"
].each do |src|
  begin
    puts "#{src.inspect} => #{Psych.load(src, aliases: true).inspect}"
  rescue Psych::SyntaxError => e
    puts "#{src.inspect} => #{e.message}"
  end
end

begin
  Psych.load("a: [", filename: "f.yml")
rescue Psych::SyntaxError => e
  p [e.file, e.line, e.column, e.offset, e.problem, e.context]
end
