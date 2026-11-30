# A receiverless call with no arguments that no method answers, in an
# instance_eval block on a boxed receiver, raises CRuby's NameError naming
# the receiver; a receiver whose class has the method answers it.
class A
  def initialize = (@iv = :iv)
  def zz = :a_zz
end
[A.new, 5, nil, "s"].each do |o|
  begin
    p(o.instance_eval { zz })
  rescue NameError => e
    p [e.class, e.message]
  end
end
