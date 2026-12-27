# A reopened Kernel's def closed by a visibility word, beside a def of the name under a condition that does not run:
# an explicit receiver meets the private method, as CRuby's does.
module Kernel
  def kp = 2
  begin; private :kp; ensure; end
  def kp = ["a"] if ARGV.size > 99
end
p((5.kp rescue :private))
p(("s".kp rescue :private))
p kp
module Kernel
  def kq = 3
  private :kq
  def kq = 4 if ARGV.size > 99
end
p((5.kq rescue :private), kq)
