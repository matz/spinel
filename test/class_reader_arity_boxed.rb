# A number, a class whose `to_s` answers an untyped value, and one with none: `to_s(2)` on the class raises,
# and that arm answered a boxed nil where the call boxed a String.
module M
  #: () -> untyped
  def to_s = self::V
  #: () -> untyped
  def inspect = self::V
end
module N; V = "3"; extend M; end
class Plain; end
def width(text) = text.bytesize
[0, 1, 2].each do |i|
  v = [5, N, Plain][i]
  begin
    puts width(v.to_s(2))
  rescue ArgumentError => e
    puts e.message
  end
  begin
    puts v.inspect(2)
  rescue ArgumentError => e
    puts e.message
  end
  puts v.to_s
end
