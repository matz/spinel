# dup and clone of an instance held in a boxed value (one made by `new` on a
# Class value) run the program's initialize_dup / initialize_clone, as on a
# typed receiver, and its initialize_copy where it has only that; an Array
# subclass instance too.

class Doc
  attr_reader :log
  def initialize_clone(o, freeze: nil) = (@log = ["clone"])
end
class Page
  attr_reader :log
  def initialize_dup(o)
    @log = ["dup"]
    super
  end
  def initialize_copy(o)
    (@log ||= []) << "copy"
  end
end
class Both
  attr_reader :log
  def initialize_copy(o) = (@log = ["copy"])
end
class Plain
  attr_reader :log
end

p [Doc, 1][0].new.clone.log
p [Doc, 1][0].new.dup.log
p [Page, 1][0].new.dup.log
p [Page, 1][0].new.clone.log
p [Both, 1][0].new.clone.log
p [Both, 1][0].new.dup.log
p [Plain, 1][0].new.clone.log
p Doc.new.clone.log
p [Doc, 1][0].new.clone(freeze: false).log
d = [Doc, 1][0].new.freeze.clone
p d.log, d.frozen?

class Stack < Array
  attr_reader :log
  def initialize_clone(o, freeze: nil)
    super
    @log = "clone"
  end
  def initialize_dup(o)
    super
    @log = "dup"
  end
end

s = Stack.new
s << 1
v = [s, 1][0]
c = v.clone
e = v.dup
p c, c.log, e, e.log
