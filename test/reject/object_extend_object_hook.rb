# A module's own extend_object decides whether the methods are added: the extend of an object is refused
module Quiet
  def self.extend_object(o) = puts("not added")
  def self.extended(o) = puts("extended")
  def quiet = 1
end
class Item; end
a = Item.new
a.extend(Quiet)
p a.respond_to?(:quiet)
p Item.new.extend(Quiet).respond_to?(:quiet)
