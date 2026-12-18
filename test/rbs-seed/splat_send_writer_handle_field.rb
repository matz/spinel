# A writer sent with one splat (`o.send(:body=, *a)`) beside a class with its
# own `body=` hands each attr writer arm the splat's element after its count
# check, an expression. Where the field is a String held as its handle (the
# signature's `@body: String`), the arm roots the value before it wraps it in
# a new handle, and the root took the expression's address: the C did not
# build. The arm roots a temp holding it now.
class SplatBodyResp
  attr_accessor :body

  def initialize
    @body = +""
  end
end

class SplatBodyPlain
  attr_accessor :body
end

class SplatBodyOwn
  def body=(v)
    @got = v
  end

  def got = @got
end

def splat_body_assign(o, *a)
  r = o.send(:body=, *a)
  r
end

objs = [SplatBodyResp.new, SplatBodyPlain.new, SplatBodyOwn.new]
s = +"q"
objs[0].body = s
objs[0].body << "y"
p s
p objs.map { |o| splat_body_assign(o, +"x") }
objs[0].body << "z"
p splat_body_assign(objs[1], 1)
p [objs[0].body, objs[1].body, objs[2].got]
