# A class method respond_to_missing? of an unrelated class answers only for
# that Class value: a rescued RuntimeError has no to_str, so String#=== on a
# String subclass pattern gives false and never asks the pattern's ==.
class H
  def self.respond_to_missing?(n, p = false) = true
end
class SS < String
  def ==(o) = true
end
s = SS.new("z")
begin
  raise "boom"
rescue StandardError
  p(case $! when s then 1 else 0 end)
  p(($! in ^s) ? 1 : 0)
end
p H.respond_to?(:anything)
