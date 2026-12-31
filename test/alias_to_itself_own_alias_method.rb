# `alias_method :m, :m` below m's def, where the class has an alias_method of its own: that one is called.
class B
  def self.alias_method(a, b) = (@got ||= []) << [a, b]
  def m = 1
  alias_method :m, :m
  p @got
end
p B.new.m
