# A method list or method_defined? called by a literal-name send answers as of
# the call, as the direct call does: a method a later body defines is not there.
class H; end
p H.public_send(:instance_methods).include?(:qux)
p H.send(:instance_methods).include?(:qux)
p H.__send__(:instance_methods, false)
p H.send("public_instance_methods").include?(:qux)
p H.send(:method_defined?, :qux)
p H.new.public_send(:methods).include?(:qux)
p H.public_send(:singleton_methods)
class H
  def qux = 1
  def self.sq = 2
end
p H.public_send(:instance_methods).include?(:qux)
p H.__send__(:instance_methods, false)
p H.send(:method_defined?, :qux)
p H.new.public_send(:methods).include?(:qux)
p H.public_send(:singleton_methods)
