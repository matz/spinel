# A class_eval whose value a statement of a module body reads, on a class
# nested in that module: the defs are made all the same.
module Esc
  class Lit; end
  class Lit2; end
  class Lit3; end
  class Lit4; end
end
module Esc
  x = Lit.class_eval { def cp = 1 }
  p x
  (Lit2.class_eval { def cp = 2 }).tap { |s| p s }
  Lit3.class_eval { def cq = 3 }.tap { }
  p(Lit4.class_eval { def a = 4; def b = 5 })
end
p Esc::Lit.new.cp
p Esc::Lit2.new.cp
p Esc::Lit3.new.cq
p Esc::Lit4.new.a + Esc::Lit4.new.b
