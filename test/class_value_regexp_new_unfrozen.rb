# A Regexp from new on a held Regexp class is not frozen, as one from Regexp.new.
def build(k, *args) = k.new(*args)
def make(k, src) = k.new(src)

[make(Regexp, "a+"), make(Regexp, /b/i), build(Regexp, "c", Regexp::IGNORECASE)].each do |r|
  p r, r.frozen?
  r.freeze
  p r.frozen?
end
k = [Regexp, String][ARGV.size]
r = k.new("d")
p r, r.frozen?
p k.new("d").equal?(r)
