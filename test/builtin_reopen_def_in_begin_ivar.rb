# A def inside a begin of a reopened builtin class (its body, a rescue,
# its else, its ensure) reads and writes the value's instance variables
class Hash
  begin
    def remember(k) = (@seen ||= []) << k
  ensure
    def seen = @seen
  end
end
class String
  begin
    def tag = @tag
    raise "no" if ARGV.size < 99
  rescue RuntimeError
    def tag! = (@tag = :rescued)
  end
end
h = { k: 1 }
p h.remember(:a), h.remember(:b), h.seen
s = +"x"
p s.tag, s.tag!, s.tag
