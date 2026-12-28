# A String that may be nil keeps the top-level def for a send: nil has no
# method of a reopened String. A String literal takes the reopened method.
def foo = nil

class String
  def foo = "re"
end

def m(v) = v.send(:foo)
m("s")
p m(nil)
p ["s"].find { false }.send(:foo)
p "lit".send(:foo)
p "a#{1}b".send(:foo)
