class A < StandardError; end
def mk(k, *a) = k.new(*a)
p mk(A, "q").message
