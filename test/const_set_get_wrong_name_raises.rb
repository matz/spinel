# const_set, const_get and const_defined? of a name that is no constant's
# raise CRuby's NameError "wrong constant name" where they run, with the
# receiver and the name it carries.
module Inner
  X = 1
end
def note(x)
  puts "arg:#{x}"
  x
end
[-> { Inner.const_set(:zz, 1) }, -> { Inner.const_set("zz", 1) }, -> { Inner.const_set(:"Z z", 1) },
 -> { Inner.const_set(:zz, note(2)) },
 -> { Inner.const_get(:zz) }, -> { Inner.const_get("zz") }, -> { Inner.const_defined?(:zz) },
 -> { Inner.const_defined?("zz") }, -> { Object.const_set(:zz, 1) }, -> { Object.const_get(:zz) },
 -> { Object.const_defined?(:zz) }, -> { Inner.const_set(:ü, 1) }].each do |f|
  begin
    p f.call
  rescue NameError => e
    p [e.class, e.message, e.name, e.receiver]
  end
end
# (a computed String names the error by that String: no Symbol of the
# name is interned in this program)
n = ["y" + "y", "X"][ARGV.size]
[-> { Inner.const_get(n) }, -> { Inner.const_defined?(n) }, -> { Inner.const_get(n.to_sym) }].each do |f|
  begin
    p f.call
  rescue NameError => e
    p [e.class, e.message, e.name]
  end
end
p Inner.const_get(:X)
