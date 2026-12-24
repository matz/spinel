define_method(:dm14) { _1 }
p [method(:dm14).arity, (dm14(1) rescue $!.class)]
define_method(:dm15) { it }
p [method(:dm15).arity, (dm15(1) rescue $!.class)]
