# An alias of an Object method under `if` or `unless` in a class body: the
# alias is made where its branch runs, and answers the builtin's method.
class K
  def known = 1
  alias orig respond_to? unless ARGV.any?
  alias cp dup if ARGV.any?
  alias same equal? if ARGV.empty?
  alias text to_s unless ARGV.size > 3
end

k = K.new
p k.orig(:known)
p k.orig(:missing)
p((k.cp rescue $!.class))
p k.same(k)
p k.same(K.new)
p k.text.class
p K.new.respond_to?(:orig)
p K.new.respond_to?(:cp)
p K.instance_methods(false).sort
