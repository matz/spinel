# `replace` with a Hash written without braces, on a receiver read out of a
# mixed Array where a Hash subclass of the program defines replace: the
# dispatch's builtin arm builds the keyword Hash from its values' temps.
class H < Hash
  def replace(o)
    o
  end
end
class S < Hash
  def replace(o) = super(o)
end
h = [H.new, 2.5][0]
p h.replace(b: 12)
s = [S.new, 2.5][0]
p s.replace(b: 12, c: "x")
p s
g = [{a: 1}, H.new, 2.5][ARGV.size]
p g.replace(b: 13)
p g
f = [2.5, H.new][ARGV.size]
begin
  f.replace(b: 1)
rescue NoMethodError => e
  p e.message
end
