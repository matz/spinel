# spinel: reject-unsupported: Object#define_singleton_method is not supported by AOT compilation
# A Proc value given to define_singleton_method on self in an eval block, which is another object there.
class Named; end
table = { tag: proc { "k" } }
Named.instance_eval { self.define_singleton_method(:tag, &table[:tag]) }
p Named.tag
o = Object.new
o.instance_eval { p define_singleton_method(:tag, &table[:tag]) }
p o.tag
