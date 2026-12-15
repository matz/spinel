# raise(*args, &block) handing on a method's own block spreads its list as
# raise(*args) does: Kernel#raise takes no block
def t
  yield
rescue => e
  p [e.class, e.message]
end
def rs(*a, &b) = raise(*a, &b)
t { rs ArgumentError, "m" }
t { rs "plain" }
t { rs TypeError }
t { rs(KeyError, "k") { :ignored } }
def ra(*a, &) = raise(*a, &)
t { ra IOError, "io" }
def fl(*a, &blk)
  fail(*a, &blk)
end
t { fl RangeError, "r" }
t { fl "f" }
