# A define_method reached through a literal-name send, whose block leaves by
# `next`: the block is the method's body, and its `next` returns.
class A
  send(:define_method, :twice) { next [] if ARGV.size > 99; 6 }
  __send__(:define_method, :half) { |x| next x / 2 if x > 1; 0 }
  public_send(:define_method, :seven) { next 7 if ARGV.size < 99; 6 }
  send("define_method", :eight) { next 8 if ARGV.size < 99; 6 }
  send("attr_accessor", :v)
end
a = A.new
p a.twice, a.half(10), a.half(1), a.seven, a.eight
a.v = 3
p a.v
