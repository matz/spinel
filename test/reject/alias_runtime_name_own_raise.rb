# spinel: reject-unsupported: unsupported call
# ... where alias_method by names the run gives is beside the program's own raise.
class P
  def f = 1
end
class C < P
  def self.raise(*) = 42
  def self.keep(m) = alias_method(m, m)
end
p C.keep([:f, :x][ARGV.size])
p C.keep([:nope, :x][ARGV.size])
