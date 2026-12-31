# A block on self.class that writes the class's instance variables, with instance_eval as with class_eval: in a class's
# method, and in a module's, where each class that includes the module has its own.
module Keep
  def add
    self.class.instance_eval { @n = (@n || 0) + 2 }
  end
  def last = self.class.instance_eval { @last = :x; @hits ||= 0; @hits += 1 }
  def me = self.class.instance_eval { @me = self }
  def peek = self.class.instance_eval { @n }
end
class A
  include Keep
  def tag; self.class.instance_eval { @tag ||= [] } << 1; end
  def both; self.class.instance_eval { @a = 1; @b &&= 2; @tag = nil }; end
  class << self; attr_reader :n, :tag, :hits; end
end
class B < A; end
p A.new.peek, A.new.add, A.new.add, B.new.add, A.n, B.n, A.new.peek
p A.new.last, A.new.last, B.new.last, A.hits, B.hits
p A.new.me, B.new.me
p A.new.tag, A.new.tag, B.new.tag, A.tag, B.tag, B.new.both, B.tag, A.tag
module M2
  def go; h = self.class.class_eval { @seen ||= {} }; h[1] = true; h.size; end
end
class B2; include M2; end
class C2 < B2; end
class D2; include M2; end
p B2.new.go, C2.new.go, D2.new.go
p B2.instance_variable_get(:@seen), D2.instance_variable_get(:@seen), C2.instance_variable_get(:@seen).equal?(B2.instance_variable_get(:@seen))
class B4; def go; h = self.class.instance_eval { @seen ||= {} }; h[1] = true; h.size; end; end
class C4 < B4; end
p B4.new.go, C4.new.go
p B4.instance_variable_get(:@seen), C4.instance_variable_get(:@seen)
