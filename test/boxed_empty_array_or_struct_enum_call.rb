# A method that answers an empty Array it starts with, or a Struct: the
# empty Array is typed only after the analysis, and an Enumerable call on
# the value, through a local too, runs on whichever one it holds.
S = Struct.new(:a, :b)
def tok(n)
  tokens = []
  return S.new(1, 2) if n > 0
  tokens
end
["3 + 4", "1"].each do |e|
  toks = tok(0)
  kinds = toks.map { |t| t =~ /\A\d/ ? "NUM" : "OP" }
  puts kinds.join(",")
end
p tok(0).map { |t| t.to_s }
p tok(1).map { |t| t * 2 }
p tok(1).select { |t| t > 1 }
x = tok(1)
p x.map { |t| t + 1 }
p tok(0).count
