# const_defined? with a name built at run time, on a local that holds a
# class or nil, knows the builtin names and the program's own, as it does
# on the constant.
class Foo; X = 1; end
k = Object
k = nil if ARGV.size > 99
p k.const_defined?(["Str", "ing"].join)
p k.const_defined?(["No", "Such"].join)
p k.const_defined?(["Fo", "o"].join)
j = Foo
j = nil if ARGV.size > 99
p j.const_get(["X"].join), j.const_defined?(["X"].join), j.const_defined?(["Y"].join)
k = nil if ARGV.size < 99
p((k.const_defined?(["X"].join) rescue :nme))
