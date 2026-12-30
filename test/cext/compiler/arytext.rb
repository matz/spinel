require_relative "arytext"
class Separator
  def to_str = " / "
end
p AryText.join([1, [2, "x"], nil, :y], ",")
p AryText.join([1, 2], nil), AryText.join([], ",")
p AryText.join(["a", "b"], Separator.new)
p AryText.join(["a\0b", "c"], "x\0y")
p AryText.text([1, "a", nil, :b])
begin
  AryText.join([1, 2], 5)
rescue TypeError => e
  p e.message
end
begin
  p AryText.join([], 5)
rescue TypeError => e
  p e.message
end
recursive = []
recursive << recursive
p AryText.text(recursive)
begin
  AryText.join(recursive, ",")
rescue ArgumentError => e
  p e.message
end
