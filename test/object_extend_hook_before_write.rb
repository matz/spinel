# x = C.new.extend(M) writes its variable after M.extended has returned
class C; end
module Raising
  def self.extended(o) = raise("no")
  def hi = 1
end
module Seen
  def self.extended(o) = p($holder.item.nil?)
  def hi = 2
end
class Holder
  attr_reader :item
  def raising = @item = C.new.extend(Raising)
  def seen = @item = C.new.extend(Seen)
end
$holder = Holder.new
begin
  $holder.raising
rescue => e
  p e.message, $holder.item.nil?
end
$holder.seen
p $holder.item.hi
begin
  x = C.new.extend(Raising)
rescue => e
  p e.message
end
p x.nil?
def in_method
  y = C.new.extend(Raising)
  y.hi
rescue
  y.nil?
end
p in_method
begin
  K = C.new.extend(Raising)
rescue => e
  p e.message
end
p defined?(K)
