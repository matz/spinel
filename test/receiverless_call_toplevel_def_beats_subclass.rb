class Foo; def call_hi = hi; end
class Sub < Foo; def hi = "sub"; end
def hi = "top"
p Sub.new.call_hi
