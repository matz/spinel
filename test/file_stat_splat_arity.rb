# File::Stat's methods take the counts CRuby's do through a splat: an empty
# one is the plain call, any other the arity error.
def links(path, *a) = File.lstat(path).nlink(*a)
def owner(path, *a) = File.lstat(path).uid(*a)
p links(".") > 0
p owner(".") >= 0
begin
  links(".", 1)
rescue ArgumentError => e
  p e.message
end
