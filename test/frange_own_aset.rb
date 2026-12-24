a = [1,2,3,4]
class Array; def []=(*a); puts "mineA"; a.last; end; end
a[0.5..1.5] = 9
p a
a[0..1] = 9
p a
x = (a[0.5..1.5] = 8)
p x
