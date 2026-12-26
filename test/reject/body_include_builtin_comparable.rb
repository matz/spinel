# include Comparable in a class method brings ==, <, between? and the rest
# when the method runs. The call used to be skipped, so == compared
# identity and include? said false: refused now.
class H
  def self.setup = include(Comparable)
  def <=>(o) = 0
end
H.setup
p H.new == H.new
p H.include?(Comparable)
