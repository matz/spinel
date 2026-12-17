# `base.class_eval(&block)` with block the parameter of the method around it,
# in a program where an unrelated block holds a def: only the blocks the
# method's calls give it decide how it runs.
[1].each { |x| def zz = 1 if ARGV.size > 99 }
def run(bases, &block)
  bases.each { |base| base.class_eval(&block) }
end
def run1(base, &block) = base.class_eval(&block)
class K; end
i = 0
run([Object]) { i += 1 }
run([String, K]) { i += 10 }
p i
run1(Object) { i += 100 }
p i
names = []
run([K, String]) { names << name }
p names
begin
  run([3]) { i += 1000 }
rescue NoMethodError => e
  p e.message
end
p i
