# A module's method_missing copied into a class raises BasicObject's error
# from its super where nothing after it in that class's chain answers: each
# includer's copy is rewritten for its own chain.
module MM
  def method_missing(n, *a) = n == :zz ? :mm : super
end
module MX
  def method_missing(n, *a) = n == :xx ? :mx : super(n, *a)
end

class K1
  include MM if ARGV.size < 3
  def method_missing(n, *a) = n == :zz ? [:k1, (super rescue $!.class)] : super
end
p K1.new.zz
p((K1.new.qq rescue [$!.class, $!.message]))

class K2
  include MM if ARGV.size > 3
  def method_missing(n, *a) = n == :zz ? [:k2, (super rescue $!.class)] : super
end
p K2.new.zz
p((K2.new.qq rescue [$!.class, $!.message]))

class K3
  include MM
end
p K3.new.zz
p((K3.new.qq(1) rescue [$!.class, $!.message, $!.args]))

class K5
  include MX
  def run = xy
end
p((K5.new.run rescue [$!.class, $!.message]))
p((K5.new.xy rescue [$!.class, $!.message]))
p K5.new.xx
