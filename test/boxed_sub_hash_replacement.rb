# sub and gsub with a regexp and a replacement held in a boxed slot: a Hash
# looks each match up (with its default), anything else is the String.
h = { "f" => "F" }
h = nil if ARGV.size > 99
p "food".sub(/./, h)
p "food".gsub(/[fo]/, h)
d = Hash.new("?")
d["o"] = "0"
d = nil if ARGV.size > 99
p "food".gsub(/[fo]/, d)
r = "x"
r = 1 if ARGV.size > 99
p "food".sub(/o/, r), "food".gsub(/o/, r)
n = {"o" => 7}
n = "s" if ARGV.size > 99
p "food".gsub(/o/, n)
