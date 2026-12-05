# match? with a Regexp held in a variable, on a value that may be a String,
# a Symbol, nil, an Integer or an object with its own match?: a String
# and a Symbol match over their text, and the others raise or call their own
def matches?(v, re) = v.match?(re)
re = /po/
p matches?("post", re), matches?(:post, re), matches?("x", re), matches?(:x, re)
p((matches?(nil, re) rescue $!.message))
p((matches?(3, re) rescue $!.message))
class Mm; def match?(r) = :own; end
p matches?(Mm.new, re)
p matches?("post", Regexp.new("st\\z")), matches?(:post, Regexp.new("\\Ap"))
