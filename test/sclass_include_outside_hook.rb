module M
  def tag = "M tag"
end
def M.included(base) = puts("included into #{base}")
def M.extended(base) = puts("extended #{base}")
class Foo
  class << self
    include M
  end
end
puts Foo.tag
