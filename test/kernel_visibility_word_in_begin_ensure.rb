# A visibility word in a `begin ... ensure` of a `module Kernel` body
# names a def made just above it, as the word written as a statement does:
# it takes effect on every object's copy of the method.
module Kernel
  def kp = 2
  def kq = 3
  def kr = 4
  begin; private :kp; ensure; end
  begin
    private :kq, :kr
  ensure
    $ens = true
  end
end
p 1
p $ens
p kp
p((5.kp rescue :private))
p((5.kq rescue :private))
p((5.kr rescue :private))
p Object.new.respond_to?(:kp)
