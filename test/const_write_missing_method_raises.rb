# A constant assigned a call of a method defined nowhere raises the
# NameError (or NoMethodError) of that call, as a local's write does,
# at the top level and in a class body; the constant is not set.
begin
  X = zz
  puts "not reached"
rescue NameError => e
  p e.class, e.name
end
begin
  Y = zz + 1
rescue NameError => e
  p e.class
end
begin
  Z = self.zz
rescue NoMethodError => e
  p e.class
end
class U
  begin
    W = zz
  rescue NameError => e
    p [:in_class, e.class]
  end
end
puts "done"
