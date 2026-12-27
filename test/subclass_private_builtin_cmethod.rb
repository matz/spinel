# A builtin class method that the subclass makes private, asked of a class in a variable.
class K < String; private_class_method :try_convert; end
class L < String; end
class J < K; end
class K9 < K; public_class_method :try_convert; end
def q(k) = k.respond_to?(:try_convert)
def qa(k) = k.respond_to?(:try_convert, true)
def qf(k, f) = k.respond_to?(:try_convert, f)
p q(K), q(L), q(J), q(K9)
p qa(K), qa(L), qa(J), qa(K9)
p qf(K, false), qf(K, true), qf(L, false), qf(J, true)
p [K, Object, L, J, 1].map { |z| z.respond_to?(:try_convert) }
p [K, Object, L, J, 1].map { |z| z.respond_to?(:try_convert, true) }
p K.respond_to?(:try_convert), K.respond_to?(:try_convert, true), J.respond_to?(:try_convert), J.respond_to?(:try_convert, true), K9.respond_to?(:try_convert)
n = ARGV.empty? ? :try_convert : :zork
p [K, L, J, K9].map { |z| z.respond_to?(n) }, [K, L, J, K9].map { |z| z.respond_to?(n, true) }
class Tty < ArgumentError; private_class_method :to_tty?; end
class Mods < Module; private_class_method :used_modules; end
z = [Tty, 1][ARGV.size]
p z.respond_to?(:to_tty?), z.respond_to?(:to_tty?, true), [Mods, 1][ARGV.size].respond_to?(:used_modules)
class Early < StandardError; end
[1].each { p [Early, 1].map { |v| v.respond_to?(:exception) } }
class Early; private_class_method :exception; end
