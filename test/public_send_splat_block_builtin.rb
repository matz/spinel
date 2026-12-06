class Object
  def try(*args, &block) = public_send(*args, &block)
end
p 1.try(:succ)
p 1.try(:to_s)
p 5.try(:to_s, 2)
p false.try(:to_s)
p true.try(:to_s)
p nil.try(:to_s)
p 1.5.try(:to_s)
p :sym.try(:to_s)
p "s".try(:to_s)
p 65.try(:digits)
p 65.try(:to_r)
p 1.try(:inspect)
p "s".try(:inspect)
p 7.try(:to_s) { |x| x }
p "s".try(:upcase)
begin
  1.try(:nope)
rescue NoMethodError => e
  puts e.message
end
