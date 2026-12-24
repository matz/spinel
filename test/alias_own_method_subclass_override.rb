class D; def m = 1; alias o m; end
class E < D; def m = 10; end
p E.new.o
