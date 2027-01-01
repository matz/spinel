def check(k)
  e = [1, 2, 3].each
  name = ["each", :each][k]
  p e.to_enum(name).class
  p e.enum_for(name).class
end
check(ARGV.size)
check(ARGV.size + 1)
