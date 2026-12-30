# A super with no method above it names the receiver's class, not the class of the method.
class S
  def i(a) = super
  def j(...) = super
end
class T < S; end
[S.new, T.new].each do |o|
  begin
    o.i(1)
  rescue NoMethodError => e
    puts e.message
    p e.name, e.args, e.receiver.equal?(o)
  end
  begin
    o.j(1)
  rescue NoMethodError => e
    puts e.message
  end
end
