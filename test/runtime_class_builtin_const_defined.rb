k = ARGV.empty? ? Process : Math
p k.const_defined?(:WNOHANG)
p STDIN.class.const_defined?(:SEEK_SET)
class Foo; include Math; end
p Foo.new.class.const_defined?(:PI)
p Foo.new.class.const_defined?(:String)
class Other
  PI = 3
end
class Empty
end
[Foo.new.class, Other.new.class, Empty.new.class].each { |cls| p cls.const_defined?(:PI) }
