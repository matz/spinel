# Zero-parameter reopened String#<< must raise ArgumentError on a boxed String
# receiver instead of falling through to builtin append.

class String
  def <<
    :zero
  end
end

s = String.new("seed")
d = [s, 1][0]
begin
  p d << 66
rescue ArgumentError => e
  p [e.class.name, d, s]
end
