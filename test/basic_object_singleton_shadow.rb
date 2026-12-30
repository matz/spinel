# A lexical alias or nested class named BasicObject keeps its own constructor even when another scope defines a
# singleton method on the same variable name.
class K
  def keep = 7
end

def unrelated
  b = K.new
  def b.extra = 8
  b.extra
end

module M
  BasicObject = K
  b = BasicObject.new
  p b.keep

  def self.run
    b = BasicObject.new
    b.keep
  end

  def self.root_blank
    a = ::BasicObject.new
    def a.tag = :root
    a.tag
  end
end

class C
  include M
  def self.run
    b = BasicObject.new
    b.keep
  end
end

module N
  class BasicObject
    def keep = 42
  end

  def self.run
    b = BasicObject.new
    b.keep
  end
end

top = BasicObject.new
def top.tag = :top
p M.run, M.root_blank, C.run, N.run, top.tag, BasicObject === top, Object === top, unrelated
