# The default inherited, included and their kin: private methods that do
# nothing, through send, an alias and a super
class Q; end
p Q.send(:inherited, Q)
%i[included extended prepended method_added method_removed method_undefined].each do |h|
  p [h, Module.new.send(h, Q), Q.send(h, Q)]
end
[-> { Q.inherited(Q) }, -> { Kernel.included(Q) }].each do |call|
  call.()
rescue NoMethodError => e
  p e.message
end
begin
  Q.send(:inherited)
rescue ArgumentError => e
  p e.message
end
begin
  Kernel.send(:inherited, Q)
rescue NoMethodError => e
  p e.message
end

# an alias of the default hook
class K
  class << self
    alias old_inherited inherited
    def inherited(k) = (@log ||= []) << old_inherited(k)
    attr_reader :log
  end
end
Class.new(K)
class K2 < K; end
p K.log

# the program replaces Class#inherited and puts it back
class Base
  def self.inherited(k)
    super
  end
end
class Class
  def hacked(k) = throw(:hook, :thrown)
  alias before inherited
  alias inherited hacked
end
p catch(:hook) { Class.new(Base); :none }
class Class
  alias inherited before
  undef_method :hacked
  undef_method :before
end
p Class.new(Base).superclass, Q.send(:inherited, Q), Class.respond_to?(:before)
