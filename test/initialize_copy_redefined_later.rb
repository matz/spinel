# dup and clone run the initialize_copy that stands at the copy, in a method
# called before and after it is defined again, and for a boxed object.
class Doc
  attr_accessor :tag
  def initialize = @tag = "new"
  def initialize_copy(o)
    @tag = "first of #{o.tag}"
  end
end
class Memo < Doc; end
def copies(x) = [x.dup.tag, x.clone.tag]
def boxed(x)
  v = [x, 1][0]
  v.dup.tag
end
d = Doc.new
m = Memo.new
p copies(d), copies(m), boxed(d), boxed(m), d.dup.tag
class Doc
  def initialize_copy(o)
    @tag = "second of #{o.tag}"
  end
end
p copies(d), copies(m), boxed(d), boxed(m), d.dup.tag
class Doc
  remove_method :initialize_copy
end
p copies(d), copies(m), boxed(d), boxed(m), d.dup.tag
