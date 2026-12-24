class C
  if ARGV.empty?
    def z(a) = a
  end
end
class D
  if ARGV.size > 3
    def z(a) = a
  end
end
begin; p C.new.z; rescue ArgumentError => e; p e.message; end
begin; p C.new.z(1,2); rescue ArgumentError => e; p e.message; end
begin; p D.new.z(1,2,3); rescue NoMethodError => e; p e.class; end
