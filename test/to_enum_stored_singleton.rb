# a program's define_singleton_method of enum_for, stored in a local and
# then walked with a block, runs that method
class E
  define_singleton_method(:enum_for) { |name| [6] }
end
k = E.enum_for(:select)
k.each { |x| p x }
