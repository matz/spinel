# Psych.dump writes a binary String with bytes past ASCII as !binary base64,
# an empty Symbol under its tag, and a character past U+FFFD as an escape.
require "psych"

bytes = "\xFF\x00\x01abc".b
puts Psych.dump(bytes)
puts Psych.dump({ "k" => bytes, bytes => 1, "l" => [bytes, "ascii".b, "two\nlines".b] })
puts Psych.dump((0..255).to_a.pack("C*"))
p Psych.load(Psych.dump(bytes)) == bytes
p Psych.load(Psych.dump(bytes)).encoding

puts Psych.dump("smile 😀")
puts Psych.dump(["😀", "é😀\nx", "\u{10FFFF}", "日本語", "\uFFFD", "\uE000"])
puts Psych.dump({ "😀" => "😀" * 40 })
p Psych.load(Psych.dump("smile 😀"))

empty = :""
puts Psych.dump(empty)
puts Psych.dump([empty, { empty => empty, "a" => empty }])
p Psych.load("- !ruby/symbol x\n")
