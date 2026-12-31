# The generated method reads VALUE of the module that defined the macro. The
# program gives the module's name another value later, so the path
# ::Lib::VALUE would find another constant then: CRuby prints 7 twice.
module Lib
  VALUE = 7
  def make(name) = define_method("#{name}_v") { VALUE }
end
class W
  extend Lib
  make :a
end
module Other
end
p W.new.a_v
Lib = Other
p W.new.a_v
