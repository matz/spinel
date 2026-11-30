# $stdin.gets sets $_, as in CRuby, so the block's `$_ << "z"` appends to the
# String being scanned (it used to be refused: the gets wrote no $_).
s = $stdin.gets
acc = []
begin
  s.scan(/./) { |m| acc << m; m << "!"; $_ << "z" if acc.size == 1 }
  p acc
rescue => e
  p [e.class, e.message]
end
p s
