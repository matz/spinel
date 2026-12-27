# send and public_send by a literal name on a Class value reach the
# class-side method_missing of the class it holds, also where another
# class defines its own public_send and the call is split on it.
class Other
  def self.method_missing(name, *args) = [:other, name, args]
end
class Plain; end
class Custom
  def self.public_send(name, *args) = [:custom, name, args]
end
def by_send(k) = k.send(:saved, 1)
def by_public(k) = k.public_send(:saved, 2)
p by_send(Other)
p by_public(Other)
p by_public(Custom)
begin
  by_send(Plain)
rescue NoMethodError => e
  p e.message
end
by_public([nil]) if ARGV.size > 99
