# A method mixes a module that holds the superclass constant's name into the
# body through send, __send__ or public_send: the mismatch still raises.
class Base; end
class Other; end
module Mx; T = Other; end
module My; T = Other; end
module N
  class C < Base; end
  class D < Base; end
  def self.mix = send(:include, Mx)
end
module P
  class E < Base; end
  def self.mix = public_send(:prepend, My)
end
T = Base
N.mix
P.mix
module N
  begin
    class C < T; def x = 1; end
  rescue TypeError => e
    puts e.message
  end
  p C.new.respond_to?(:x)
end
module P
  begin
    class E < T; def x = 1; end
  rescue TypeError => e
    puts e.message
  end
  p E.new.respond_to?(:x)
end
