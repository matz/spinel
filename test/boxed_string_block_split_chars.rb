# split, chars, bytes, codepoints and grapheme_clusters with a block on a
# String held in a boxed slot yield each piece, as on a typed String.
x = "a,b"
x = 7 if ARGV.size > 99
r = []
x.split(",") { |q| r << q }
p r
x.chars { |ch| r << ch }
x.bytes { |by| r << by }
x.codepoints { |cp| r << cp }
x.grapheme_clusters { |g| r << g }
p r
y = [1, "c d"][1 - ARGV.size]
y.split { |w| p w }
def f(z) = z.split(",") { |q| p q }
f("u,v")
f(3) if ARGV.size > 99
