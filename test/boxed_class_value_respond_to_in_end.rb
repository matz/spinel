# respond_to? on a boxed value that may be a class object, of a singleton
# method defined later, inside END: only the classes the value may be get an arm.
class A14; end
p A14.respond_to?(:z)
def A14.z = 1
class A18; end
class B18 < A18; end
END { p [A18, 1][0].respond_to?(:z), [B18, 1][0].respond_to?(:z), [A14, "s"][0].respond_to?(:z) }
p [A18, 1][0].respond_to?(:z)
def A18.z = 1
p [A18, 1][0].respond_to?(:z), [B18, :x][0].respond_to?(:z)
k = [A14, A18, 2.0]
k.each { |v| p v.respond_to?(:z) }
p [A18, 1][0].respond_to?(:new), [1, A18][0].respond_to?(:z)
