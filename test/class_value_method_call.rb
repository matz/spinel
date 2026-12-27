# A Method bound to a class value that is not a statically-known constant
# (`self.class.method(:cm)` in a class another class inherits from, so
# self.class names no one class) calls the class method of the class the
# value holds at run time: directly, through a poly slot, or through
# #to_proc, in both int-overflow modes, as CRuby does.

def expect_nome(label)
  yield
  puts "#{label}: no raise"
rescue NoMethodError
  puts "#{label}: NoMethodError"
end

class ClassValueTarget
  def self.cm(a) = a
  def direct = self.class.method(:cm).call(3)
  def direct_proc = self.class.method(:cm).to_proc.call(3)
  def poly = (a = [self.class.method(:cm)]; a[0].call(3))
  def poly_proc = (a = [self.class.method(:cm)]; a[0].to_proc.call(3))
end
class ClassValueSub < ClassValueTarget; end

expect_nome("class_value_call")     { ClassValueTarget.new.direct }
expect_nome("class_value_toproc")   { ClassValueTarget.new.direct_proc }
expect_nome("class_value_poly")     { ClassValueTarget.new.poly }
expect_nome("class_value_polyproc") { ClassValueTarget.new.poly_proc }
