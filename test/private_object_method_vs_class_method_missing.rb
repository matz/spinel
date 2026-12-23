class Object; def pomm = :pomm; private :pomm; end
class B; def method_missing(n, *a) = n == :zzz ? 1 : super; end
p (B.new.pomm rescue $!.class)
class Plain; end
p (Plain.new.pomm rescue $!.class)
