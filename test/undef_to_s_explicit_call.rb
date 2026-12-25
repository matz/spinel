class C
  def to_s; "c"; end
end
class C
  undef_method :to_s
end
d = C.new
begin; puts d.to_s; rescue NoMethodError => e; puts "ts2 #{e.class}"; end
