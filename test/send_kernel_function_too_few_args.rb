# A computed send of a name that is a Kernel private function reaches
# Kernel's function on an object whose class has no method of the name,
# as send reaches a private method: given fewer arguments than the function
# takes, it raises CRuby's ArgumentError, not a NoMethodError for a private
# method. An object whose class defines the name answers with its own.
class Rec
  def select = 1
end
class Other; end

def invoke(r, n) = (r.__send__(n) rescue "#{$!.class}: #{$!.message}")

[Rec.new, Other.new].each do |r|
  p [invoke(r, :load), invoke(r, :select), invoke(r, :putc), invoke(r, :Integer)]
end
