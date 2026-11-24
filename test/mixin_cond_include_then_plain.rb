# An include under a condition that does not hold, then a plain include of
# the same module: the plain one mixes the module in where it runs, as in
# CRuby. And the other orders and conditions.
module M; def m = [:m, (super rescue :none)]; def m2 = 2; end
class Base0; def m = :base; end
class K1 < Base0
  include M if ARGV.size > 3
  include M
end
class K2 < Base0
  include M
  include M if ARGV.size > 3
end
class K3 < Base0
  include M if ARGV.size > 3
  include M if ARGV.empty?
end
class K4 < Base0
  include M if ARGV.empty?
  include M if ARGV.size > 3
end
class K5 < Base0
  include M if ARGV.size > 3
end
class K5
  include M
end
[K1, K2, K3, K4, K5].each do |k|
  p [k.new.m, (k.new.m2 rescue $!.class), k.method_defined?(:m2), k.new.respond_to?(:m2)]
end
p K1.include?(M), K1.ancestors.take(3), K1.instance_methods(false).sort
