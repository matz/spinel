class Foo; def call_hi = hi; def call_blk = [1].map { hi }; def call_l = -> { hi }.call; end
class Sub < Foo; def hi = "sub"; end
def hi = "top"
p Sub.new.call_hi
p Sub.new.call_blk
p Sub.new.call_l
