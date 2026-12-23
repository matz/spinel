# Symbol#to_proc blocks in instance_eval, instance_exec, class_eval,
# module_eval, class_exec, module_exec, Class.new, Module.new, Struct.new,
# Data.define, and define_method.

p [:ie, "hello".instance_eval(&:upcase)]
p [:ix, "hello".instance_exec("ab", "a", "x", &:tr)]
p [:ix0, ("hello".instance_exec(&:upcase) rescue [$!.class, $!.message])]
p [:ce, String.class_eval(&:name)]
p [:cx, String.class_exec(String, &:name)]
p [:cx0, (String.class_exec(&:name) rescue [$!.class, $!.message])]
p [:me, Kernel.module_eval(&:name)]
p [:cn, Class.new(&:superclass).superclass]
p [:mn, Module.new(&:instance_methods).class]
p [:struct_sym, Struct.new(:a, &:members).members]
p [:data_sym, Data.define(:a, &:members).members]
Struct.new(:a) { |cls| p [:struct_arg, cls == self] }
Data.define(:a) { |cls| p [:data_arg, cls == self] }

class A
  define_method(:up, &:upcase)
  define_method(:call_map, &:map)
end

p [:dm_no_arg, (A.new.up rescue [$!.class, $!.message])]
p [:dm_with_arg, A.new.up("abc")]
p [:dm_blk, A.new.call_map([1, 2]) { |x| x * 10 }]
p [:sym_proc_blk, :map.to_proc.call([1, 2]) { |x| x * 3 }]

class Priv
  private
  def secret; :shh; end
end

p [:priv_ie, (Priv.new.instance_eval(&:secret) rescue [$!.class, $!.message])]
p [:priv_proc, (:secret.to_proc.call(Priv.new) rescue [$!.class, $!.message])]

class Kw
  def kw(a:, b: 2); [a, b]; end
end

p [:kw_as_recv, Object.new.instance_exec(a: 1, &:keys)]
p [:ie_kw, Object.new.instance_exec(Kw.new, a: 10, &:kw)]
p [:dm_kw, Class.new { define_method(:f, &:kw) }.new.f(Kw.new, a: 20)]
