# A visibility word of a `module Kernel` body inside a begin (with ensure
# or rescue) or in a block names the def above it: no NameError, and the
# begin's word takes effect on every object.
module Kernel
  def ka = 1
  def kb = 2
  def kc = 3
  begin; private :ka; ensure; end
  begin; private :kb; rescue; p :rescued; end
  x = begin; private :kc; ensure; end
  p x
  1.times { private :kc }
end
p 1
class Foo
  def all = [ka, kb, kc]
end
p Foo.new.all
%i[ka kb].each do |m|
  p [m, Object.new.respond_to?(m)]
end
p((Object.new.ka rescue $!.class))
p((Object.new.kb rescue $!.class))

# A word in a block the body runs makes the copy every object answers
# private too, and one under a condition where the condition holds.
module Kernel
  def kp = 4
  1.times { private :kp }
  def kq = 5
  private :kq if ARGV.empty?
  def kr = 6
  [1, 2].each { |_| public :kr }
end
p Kernel.private_method_defined?(:kp)
p((Object.new.kp rescue :private))
p((Object.new.kq rescue :private))
p Object.new.kr
p [kp, kq, kr]
