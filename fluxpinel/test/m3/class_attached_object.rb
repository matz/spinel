class Foo; end
module Bar; end
obj = Object.new
str = +"hello"
anon_cls = Class.new
anon_mod = Module.new

p [Foo.singleton_class.attached_object.equal?(Foo),
   Bar.singleton_class.attached_object.equal?(Bar),
   obj.singleton_class.attached_object.equal?(obj),
   str.singleton_class.attached_object.equal?(str),
   anon_cls.singleton_class.attached_object.equal?(anon_cls),
   anon_mod.singleton_class.attached_object.equal?(anon_mod),
   Integer.singleton_class.attached_object.equal?(Integer),
   Foo.singleton_class.singleton_class.attached_object.equal?(Foo.singleton_class)]

p [Class.method_defined?(:attached_object),
   Module.method_defined?(:attached_object),
   Foo.respond_to?(:attached_object),
   Bar.respond_to?(:attached_object)]

p(begin; Foo.attached_object; rescue => e; [e.class, e.message]; end)
p(begin; Object.attached_object; rescue => e; [e.class, e.message]; end)
p(begin; TrueClass.attached_object; rescue => e; [e.class, e.message]; end)
p(begin; anon_cls.attached_object; rescue => e; [e.class, e.message.sub(/0x\h+/, "0xX")]; end)
p(begin; Bar.attached_object; rescue NoMethodError; :no_method; end)
p(begin; Foo.singleton_class.attached_object(1); rescue => e; [e.class, e.message]; end)
