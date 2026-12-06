# alias_method by names the run gives, in a class method on its own class:
# a name aliased to itself (activesupport's silence_redefinition_of_method)
# is the method it was, so a later def still replaces it; an alias under a
# new name answers to reflection by a name the run gives, with the old
# method's visibility; and a name no method has raises NameError.
class Shape
  def self.silence(method)
    alias_method method, method if method_defined?(method) || private_method_defined?(method)
  end
  def self.copy(new_name, old_name) = alias_method(new_name, old_name)
  def area = 1
  def secret = 2
  private :secret
  silence :area
  def area = 3
end
class Square < Shape
  silence :area
  def area = 4
end

Shape.copy(:wide_area, :area)
Square.copy("hidden", :secret)
p [Shape.new.area, Square.new.area]
fresh = :wide_area
hidden = "hidden"
p [Shape.method_defined?(fresh), Square.method_defined?(fresh), Shape.method_defined?(hidden)]
p [Square.private_method_defined?(hidden), Square.public_method_defined?(hidden)]
sq = Square.new
p [sq.respond_to?(fresh), sq.respond_to?(hidden)]
begin
  Shape.copy(:wide_area, :nothing)
rescue NameError => e
  puts e.message
end
