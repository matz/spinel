# x.extend(M) answers the object where M's extended hook takes the variable away, and a def on an object extended in a begin
class C; end
module M
  def self.extended(o) = $holder.drop
  def hi = 1
end
module Noted
  def self.extended(o) = puts("noted")
  def ho = 2
end
class Holder
  attr_reader :item
  def initialize = @item = C.new
  def drop = remove_instance_variable(:@item)
  def go = @item.extend(M)
end
$holder = Holder.new
p $holder.go.nil?
p $holder.item.nil?
begin
  y = C.new.extend(Noted)
  def y.extra = 7
  p y.extra, y.ho
end
