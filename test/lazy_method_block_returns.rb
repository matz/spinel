# A method that answers a lazy chain is compiled into the call that forces it,
# except where a block of the chain reads the method itself: its `return`
# ended the program, and its `__method__` was nil.
def returns = (4..6).lazy.map { |x| return 5 }
begin
  p returns.to_a
rescue LocalJumpError => e
  p e.class
end
def named = (4..6).lazy.map { |x| [__method__, x] }
p named.to_a, named.first(1)
def plain = (4..6).lazy.map { |x| next 0 if x == 5; x }
p plain.to_a
p :end
