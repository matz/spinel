class B < Array
  undef_method :last
end
b = B.new([1])
begin
  p b.last
rescue NoMethodError => e
  p e.class
end
begin
  p b.instance_eval { last }
rescue NameError => e
  p e.class
end
