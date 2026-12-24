class Base
  def self.subs = @subs
  def self.inh2(k)
    (@subs ||= []) << k
  end
end
class A < Base; end
A.__send__(:inh2, 5)
p Base.subs
p A.subs
