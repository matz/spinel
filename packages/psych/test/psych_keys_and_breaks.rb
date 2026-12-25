# Pairs, keys and anchors that YAML writes in short, and the breaks of a dump
require "yaml"

docs = [
  "[ ? a:b ]", "[ ? a:b, 1 ]", "[ ? a : b ]", "[ ? a\n: b, ? c ]", "[ ? [1], ? {a: 1} ]", "[[? 1:true ]]: 1\n[ ]: 2",
  "&k [1]: v\nw: *k\n", "&k {a: 1}: v\nw: *k\nz: 1\n", "&k []: &j\n  a: 1\nb: *j\n", "a:\n  &k [1]: v\n  w: 1\nb: 2\n",
  "? a\n: &n\n- 1\n", "? [a, b]\n: &n\n- a\n- b\nc: *n\n", "? a\n: &n\n  - 1\n", "- &n\n- 1\n",
  "&a [*a]: v", "x: &a 1\n&a [*a]: v", "&a {b: *a}: v",
  "a: &a\n  b: 1\n  <<: *a", "a: &a\n  c: 1\n  <<: [*a, {d: 1}]", "a: &n\n  *n : 1\n  <<: *n\n",
  "a: b\n  c\n\n  d", "[a\n b\n\n c]",
  "k: &a\n  !!seq\n- x\n- y\nz: *a\n", "k: !!seq\n  &a\n- x\nz: *a\n", "k:\n  &a\n- x\n", "a:\n  k: &a\n    !!seq\n  - x\n  z: *a\n",
  "&a [&a 1]: *a", "&a [&a [2]]: *a", "- &a {k: &a 1}\n- *a", "- &a\n  - &a 1\n- *a", "[&a [&a 1], *a]", "- &a !!seq [&a 1]\n- *a",
  "- &a [&a 1, &a 2]\n- *a", "- &a [*a]\n- *a",
  # properties on lines of their own are the node's, or the mapping's when its first key follows
  "&a\n[x]: *a\n", "&a [x]: *a\n", "- &a\n  [x]: *a\n- *a\n", "&a\n&b x: *a\ny: *b\n", "&a\n&b [x]: *a\ny: *b\n", "&a\n!!str 1: *a\n",
  "k: &a\n  !!seq\n- &a 1\nz: *a\n", "k: !!seq\n  &a\n- &a 1\nz: *a\n", "k: &a\n  !!seq\n- *a\n", "k: &a\n  !!map\n  x: *a\n", "&a\n!!map\nx: *a\n",
  "k: !!str\n  &a 1\nz: *a\n", "k: &a\n  !!seq [1, *a]\n", "k: &a\n  &b\n- 1\n", "&a\n&b\n- 1\n", "&a\n*a\n", "!!str\n1\n", "!!str\n&b\n- *b\n",
  "&a\n&a [x]: *a\n", "&a\n&b [&a 1]: *a\n",
  # and what cannot follow a property on its line is refused there too
  "&n\n!!str - : v\n", "&n\n! - :\n", "&n\n&m - : v\n", "a: &n\n  !!str - : v\n", "&n\n!!map - : v\n", "&n\n! ? a\n", "&n\n! : v\n",
  "&n\n! *n : v\n", "- !!map\n  *n\n", "&n\n&m |: v\n", "&n\n&m `x\n", "&n\n!!str &m x\n", "&n\n! -: v\n", "&n\n! [- a]\n", "&n\n! |\n  t\n",
  # an alias in a flow collection that is the first key, to the anchor of the line above, is the mapping
  "&a\n[*a]: v\n", "- &a\n [&a 1]: v\n- *a\n", "- &a\n  {y: *a}: 1\n- *a\n", "&a\n[*a]\n", "&a\n[\"]:\", *a]: 1\n",
  "- &a\n  !!seq [x]: v\n- *a\n", "- &a\n  !!map {x: y}: v\n- *a\n", "- &a\n  !!seq [x]: v\n  z: *a\n- *a\n",
  # the token after an empty root is read, and has to be right
  "&a\n*", "&a\n&b |0", "&a\n&b %", "&a\n&b *", "&a\n&b |+-", "&a\n&b \"x", "&a\n&b | x", "&a\n&b\n&", "&a\n*a", "&a\n&b |", "&a\n&b |2- # c", "&a\n&b x", "&a\n&b [",
  "- &b *a", "x: ! *a", "&b *a : 1",
  # a mapping that is inside a key of its own, merged into itself
  "a: &a\n  ? [*a]\n  : 1\n  <<: *a\n", "a: &a\n  ? {k: *a}\n  : 1\n  <<: *a\n", "a: &a\n  [*a]: 1\n  <<: *a\n", "a: &a\n  b: [*a]\n  <<: *a\n", "a: &a\n  b: [*a]\n  ? [*a]\n  : 1\n  <<: *a\n",
]
docs.each do |doc|
  r = Psych.load(doc, aliases: true)
  puts "#{doc.dump}: #{r.inspect}"
rescue Psych::SyntaxError
  puts "#{doc.dump}: SyntaxError"
rescue RuntimeError => e
  puts "#{doc.dump}: #{e.message}"
end

["x\u2029y\nz", "a\u2028b", "a\n\u2028\nb", "\u2028a\nb", "a\nb\u2028", " a\u2028\nb", "a\u0085b\nc", "\u0085", "k\u2028"].each do |s|
  d = Psych.dump({ "a" => s })
  puts "#{s.dump}: #{d.dump} #{Psych.load(d)["a"] == s}"
end
p Psych.load("[a" + "\n word" * 5_000 + "]")[0].size
