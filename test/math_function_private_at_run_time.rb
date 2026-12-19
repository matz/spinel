# A Math function a method of a Math reopening makes private when it runs:
# the call raises the private NoMethodError and respond_to? answers false
# until a public_class_method runs.
module Math
  def self.hide = private_class_method(:cbrt)
  def self.show = public_class_method(:cbrt)
end
p Math.cbrt(8)
p Math.respond_to?(:cbrt)
p Math.hide
begin
  Math.cbrt(8)
rescue NoMethodError => e
  puts e.message
  p e.name
end
p Math.respond_to?(:cbrt)
p Math.respond_to?(:cbrt, true)
Math.show
p Math.cbrt(27)
p Math.respond_to?(:cbrt)
p Math.sqrt(4)
