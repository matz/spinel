# Marshal of classes and modules in a program whose kernel uses Marshal too:
# the classes of the program, of the kernel and of Ruby, on both sides.
def t(l)
  r = begin; yield; rescue Exception => e; "#{e.class}: #{e.message.sub(/0x\h+/, 'XX')}"; end
  puts "#{l} #{r.inspect}"
end

class Mine
  attr_accessor :v
end
module Outer
  module Inner; end
  class Deep < Mine; end
end

values = [Mine, Outer, Outer::Inner, Outer::Deep, String, Comparable, FxKernel, FxKernel::Crate]
values.each do |k|
  t("dump #{k}") { Marshal.dump(k) }
  t("kernel dump #{k}") { FxKernel.dumped(k) }
  t("load #{k}") { Marshal.load(Marshal.dump(k)).equal?(k) }
  t("kernel load #{k}") { FxKernel.loaded(FxKernel.dumped(k)).equal?(k) }
end
t("nested") { Marshal.load(Marshal.dump({ a: [Mine, Outer], "b" => [String, 1] })) }

t("anonymous class") { Marshal.dump(Class.new) }
t("anonymous module") { Marshal.dump(Module.new) }
t("singleton class") { Marshal.dump(Mine.singleton_class) }
t("no such class") { Marshal.load("\x04\bc\tNope") }
t("module as class") { Marshal.load("\x04\bc\nOuter") }

m = Mine.new
m.v = [1, :two, "three"]
t("object") { Marshal.load(Marshal.dump(m)).v }
t("kernel object") { FxKernel.loaded(FxKernel.dumped(FxKernel::Crate.new([1, "x"]))).item }
t("kernel object here") { Marshal.load(Marshal.dump(FxKernel::Crate.new(:it))).item }
t("regexp") { Marshal.load(Marshal.dump(/a.b/i)) }
t("bare") { Marshal.load(Marshal.dump(Object.new)).class }
