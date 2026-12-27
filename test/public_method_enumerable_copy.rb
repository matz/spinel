# public_method of a name Enumerable's Ruby definitions serve, in a program
# that takes no Method of it any other way.
p [1, 2].public_method(:group_by).call { |x| x.odd? }
p [1, 2].public_method(:each_with_object).call([]) { |x, a| a << x }
p [1, 2].public_method(:grep).call(1)
