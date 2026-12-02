# Boxed String#<< dispatches to reopened String#<< and String subclass #<<
# without overwriting the receiver variable with the method's return value.

class String
  def <<(x)
    yield x if block_given?
    p [:reopen, x]
    replace("override") if x == "x"
    :ret
  end
end

class SubStr < String
  def <<(x)
    p [:sub, x]
    :sub_ret
  end
end

s = String.new("seed")
d = [s, 1][0]
r = (d << 66)
p [r, d, s, d.equal?(s)]

p ->(q = nil) { res = (q << "x"); [res, q] }.call(s), s

sub = SubStr.new("hi")
ds = [sub, 1][0]
rs = (ds << 99)
p [rs, ds, sub, ds.equal?(sub)]
