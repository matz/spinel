# A method's own &block handed to chars, bytes, codepoints or
# grapheme_clusters on a boxed receiver: the block's form where one was
# given, the blockless Array where none was.
class Object
  def fwd_chars(&b) = self.chars(&b)
  def fwd_bytes(&b) = self.bytes(&b)
  def fwd_codepoints(&b) = codepoints(&b)
  def fwd_clusters(&b) = grapheme_clusters(&b)
end
p "ab".fwd_chars { |c| p c }
p "ab".fwd_bytes { |c| p c }
p "ab".fwd_codepoints { |c| p c }
p "ab".fwd_clusters { |c| p c }
p "ab".fwd_chars
p "ab".fwd_bytes
p "ab".fwd_codepoints
p "ab".fwd_clusters
def each_piece(o, &b) = o.chars(&b)
p each_piece("cd") { |c| p c }
p each_piece("cd")
begin
  each_piece(1)
rescue NoMethodError => e
  puts e.message
end
begin
  [1].fwd_bytes { }
rescue NoMethodError => e
  puts e.message
end
