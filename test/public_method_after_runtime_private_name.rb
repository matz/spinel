# public_method and public_instance_method of a method that private(n),
# with n known only at run time, made private: NameError, as the method is
# private by then; method still finds it.
class A
  def self.hide(n) = private(n)
  def four = "four"
  def five = "five"
end
a = A.new
A.hide([:four][0])
begin
  p a.public_method(:four).call
rescue NameError => e
  puts "NameError: #{e.message}"
end
begin
  p A.public_instance_method(:four)
rescue NameError => e
  puts "NameError: #{e.message}"
end
p a.method(:four).call
p a.public_method(:five).call
a = [a][0]
