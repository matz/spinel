# Module#clone of a module held in a local is a new anonymous module, as
# Class#dup is (module_dup_copy.rb). Refused (docs/limitations.md).
# spinel: reject-unsupported: dup or clone of a Class or Module
x = Comparable
y = x.clone
p y.equal?(x), y.name
