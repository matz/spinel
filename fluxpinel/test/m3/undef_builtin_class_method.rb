# undef and undef_method of a builtin method of a class or a module itself
def t(l) = (r = begin; yield; rescue NameError, ArgumentError => e; "#{e.class} #{e.message[/\A[^\n]*/].gsub(/0x\h+/, "")}"; end; puts "#{l}: #{r.inspect}")
module Marshal
  class << self
    alias old_dump dump
    undef_method :dump
  end
end
t("gone") { Marshal.dump(1) }
t("alias") { Marshal.old_dump(1).size }
t("respond") { [Marshal.respond_to?(:dump), Marshal.respond_to?(:load)] }
module Marshal
  def self.dump(*a) = [:new, old_dump(*a).size]
end
t("new") { Marshal.dump(1) }
class << File; undef exist?; end
t("File.exist?") { File.exist?("/") }
t("File.file?") { File.file?("/") }
class SF < File; end
t("SF.exist?") { SF.exist?("/") }
class << Math; undef_method :sqrt; end
t("Math.sqrt") { Math.sqrt(4) }
t("Math.cbrt") { Math.cbrt(27) }
class << Process; undef clock_gettime; end
t("clock") { Process.clock_gettime(1) }
class << Time; undef now; end
t("Time.now") { Time.now.class }
t("missing") { class << Marshal; undef nope; end }
t("missing2") { Marshal.singleton_class.send(:undef_method, :zz) }
t("twice") { class << Marshal; undef load; end; class << Marshal; undef load; end }
class A; def self.x = 1; end
class B < A; class << self; undef x; end; end
t("B.x") { B.x }
t("A.x") { A.x }
class SA < Array; class << self; undef try_convert; end; end
t("SA") { SA.try_convert([1]) }
t("Array") { Array.try_convert([1]) }
class << Integer; undef sqrt; end
t("Integer.sqrt") { Integer.sqrt(4) }
t("name") { class << Marshal; undef name; end; Marshal.name }
t("other 1") { Class.new { class << self; undef new; end }.new }
t("other 2") { k = Class.new { class << self; undef_method :new; end }; [k.respond_to?(:new), k.allocate.class == k] }
t("other 3") { class Nn; class << self; undef new, allocate; end; end; Nn.allocate }
t("other 4") { Class.new(Nn).new }
t("other 5") { m = Module.new { class << self; undef instance_methods; end }; m.instance_methods }
t("other 6") { m = Module.new { class << self; undef new; end }; m }
class Module; undef const_missing_x rescue 1; end
class Class; undef_method :superclass; end
t("other 7") { class Oo; class << self; undef superclass; end; end }
t("other 8") { String.superclass }

# what the class does not have, as Class or the class itself undefines it, is a NameError
class Mine; end
class Lower < Mine; end
def undefines(c, name)
  c.singleton_class.send(:undef_method, name)
  "undefined"
rescue NameError => e
  e.message
end
[Array, Class, Module, Object, Mine, Lower, Comparable].each do |c|
  %i[refine module_function append_features prepend_features extend_object].each { |n| puts "#{c} #{n}: #{undefines(c, n)}" }
end
[Integer, Float, Encoding, Method, NilClass, Rational, Complex, Symbol, Struct, String, Mine, Module].each do |c|
  %i[allocate new].each { |n| puts "#{c} #{n}: #{undefines(c, n)}" }
end
[[Array, :const_added], [Mine, :const_added], [ObjectSpace, :count_objects], [ObjectSpace, :garbage_collect], [ObjectSpace, :_id2ref], [Random, :state], [Random, :left],
 [Rational, :convert], [Time, :_load], [Random, :nope]].each { |c, n| puts "#{c} #{n}: #{undefines(c, n)}" }
