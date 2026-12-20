# A class_eval or module_eval block on a builtin class or module that runs
# other statements beside its definitions runs them with self the class,
# and its definitions, declarations and attributes take effect.
String.class_eval do
  def hi = 1
  puts "e"
end
p "x".hi
String.class_eval { puts "f"; def hi2 = 2 }
p "x".hi2
Integer.class_eval do
  def dbl = self * 2
  p self
end
p 3.dbl
Array.class_eval do
  def sec = self[1]
  x = 1 + 2
  p x
end
p [4, 5].sec
Enumerable.module_eval do
  def cnt2 = count * 2
  puts "m"
end
p [1, 2].cnt2
X = 3
Hash.class_eval do
  def hx = X
  p X
end
p({}.hx)
String.class_eval do
  attr_accessor :tag
  puts "t"
end
s = +"a"
s.tag = 4
p s.tag
Float.class_eval do
  def half = self / 2
  alias_method :hf, :half
  $g = 9
end
p 3.0.hf, $g
String.class_eval do
  def hid = 1
  private :hid
  puts "p"
end
begin
  "x".hid
rescue NoMethodError => e
  puts e.class
end
