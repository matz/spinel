# public_send(*args, &block) in a method added to Object: with no block the
# arm is the blockless call, with one the block's form.
module Tryable
  def try(*args, &block) = public_send(*args, &block)
end
class Object
  include Tryable
end
class Integer
  def itry(*args, &block) = public_send(*args, &block)
end
class String
  def stry(*args, &block) = public_send(*args, &block)
end
p "s".try(:chars)
p "s".try(:bytes)
p "ab".try(:chars) { |c| p c }
p "ab".try(:bytes) { |c| p c }
p "s".try(:codepoints)
p "s".try(:size)
p "s".try(:upcase)
p 1.try(:succ)
p 1.try(:to_s)
p 65.try(:to_s, 2)
p 1.itry(:to_s)
p 1.itry(:to_s, 2)
p 1.itry(:succ)
p "s".stry(:to_s)
p "s".stry(:chars)
p "ab".stry(:chars) { |c| p c }
p [3, 1].try(:first)
p [3, 1].try(:first, 1)
p [3, 1].try(:map) { |x| x + 1 }
p [3, 1].try(:size)
begin
  1.try(:chars)
rescue NoMethodError => e
  puts e.message
end
