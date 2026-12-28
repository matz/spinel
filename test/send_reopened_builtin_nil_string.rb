# A String that may be nil keeps the top-level def for a send: nil has no
# method of a reopened String. A String literal takes the reopened method.
def m = :top

class String
  def m = size > 1 ? self[1..] : nil
end

s = "a"
s = s.send(:m)
p s.send(:m)
p "abc".send(:m)
p "a#{1}c".send(:m)
