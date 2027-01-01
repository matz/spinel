# A visibility word in the block of a class_eval at the top level, which may
# not run, and one a method body runs later: each takes effect where it runs.
class K
  def s = 1
  def t = 2
end
def z = K.class_eval { public :s; private :t }
def y = K.class_eval { protected :s }
def ask = [(K.new.s rescue $!.message), (K.new.t rescue $!.message), K.new.respond_to?(:s), K.public_instance_methods(false).sort, K.private_method_defined?(:t)]
p ask
K.class_eval { private :s } if ARGV.empty?
p ask
K.class_eval { public :t } unless ARGV.empty?
p ask
z
p ask
y
p ask
K.class_eval { private :s } if ARGV.empty?
p ask
z
p ask

class L
  def s = 1
end
L.class_eval { private :s } if ARGV.empty?
def open_l = L.class_eval { public :s }
p((L.new.s rescue $!.message))
open_l
p((L.new.s rescue $!.message))
