class Foo; def m = "orig"; end
module M; class K; end; end
K = Foo.new
def (K).m = "K's"
p K.m, Foo.new.m
