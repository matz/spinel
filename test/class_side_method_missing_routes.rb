# A class's own method_missing (def self.method_missing) and
# respond_to_missing? answer for the class: a send of the name, a computed
# send, an attribute assignment, respond_to? and a Method of the name, as a
# call written straight on the class does.
class CsmK
  def self.method_missing(name, *args)
    $log << name
    [:mm, name, args]
  end

  def self.respond_to_missing?(name, priv = false) = name == :zork || super
end
$log = []
p CsmK.zork(1)
p CsmK.send(:zork, 2)
p CsmK.__send__(:zork, 2, 3)
p(CsmK.color = "red")
p $log
class CsmS < CsmK; end
p CsmS.send(:zork, 2)
n = [:zork, :other][0]
p CsmK.send(n, 3)
p CsmK.public_send(n, 4)
p CsmK.respond_to?(:zork)
p CsmK.respond_to?(:other)
p CsmK.respond_to?(n)
m = CsmK.method(:zork)
p m.call(1)
p m.name
p m.arity
begin
  CsmK.method(:nope)
rescue NameError => e
  p e.message
end
