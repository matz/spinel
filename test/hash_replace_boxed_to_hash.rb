# Hash#replace on a boxed Hash converts a source object through its
# to_hash, after the frozen check, and reports a bad answer or no to_hash
# as CRuby's TypeError
class TH
  def to_hash
    puts "to_hash"
    { b: 2 }
  end
end
class Bad
  def to_hash = 5
end
class None; end
h = [{ a: 1 }].first
h.replace(TH.new)
p h
[Bad.new, None.new, nil, 3].each do |src|
  h.replace(src)
rescue TypeError => e
  p e.message
end
p h
f = [{ a: 1 }.freeze].first
begin
  f.replace(TH.new)
rescue FrozenError => e
  p e.class
end
g = [{ z: 9, y: 8 }, 1][ARGV.size]
g.replace(TH.new)
p g, g.size
