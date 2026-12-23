# A bad or missing name of remove_instance_variable on a boxed receiver raises CRuby's error.
class C; def initialize = @a = 1; end
def rm(o, n)
  o.remove_instance_variable(n)
rescue TypeError, NameError, FrozenError => e
  "#{e.class}: #{e.message.sub(/0x\h+/, "0x")}"
end

o = [C.new, 1][ARGV.size]
p rm(o, 1), rm(o, nil), rm(o, 1.5), rm(o, [:@a])
p rm(o, "@"), rm(o, "@1"), rm(o, "@@a"), rm(o, "a"), rm(o, ""), rm(o, :"@"), rm(o, "@a b")
p rm(o, :@zz), rm(o, "@a")

f = [C.new.freeze, 1][ARGV.size]
p rm(f, :@zz), rm(f, :@a), rm(f, 1), rm(f, "@1")

# the same names through instance_variable_get
begin
  p o.instance_variable_get(["@1", :@a][ARGV.size])
rescue NameError => e
  puts e.message
end

# a name is checked once and then known: a bad one raises each time
class Kept; def initialize = (@a = 1); end
kept = Kept.new
names = [:@a, :@b, :a, :@a, :@b, :a, "@a".to_sym]
names.each do |n|
  p [kept.instance_variable_get(n), kept.instance_variable_defined?(n)]
rescue NameError => e
  puts e.message
end
