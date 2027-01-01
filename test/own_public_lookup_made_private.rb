# A class's own method named as one of Object's lookups or Method makers is
# that method: a bare or self call of it runs it once a word made it private,
# and a call on it is refused.
class OwnPublicMethod
  def public_method(n) = "mine #{n}"
  def bare = public_method(:a)
  def on_self = self.public_method(:b)
  private :public_method if ARGV.empty?
end
class OwnPublicSend
  def public_send(n) = "sent #{n}"
  def bare = public_send(:c)
  def on_self = self.public_send(:d)
  private :public_send if ARGV.empty?
end
p OwnPublicMethod.new.bare, OwnPublicMethod.new.on_self
p OwnPublicSend.new.bare, OwnPublicSend.new.on_self
begin
  OwnPublicMethod.new.public_method(:e)
rescue NoMethodError => e
  puts e.message
end
begin
  OwnPublicSend.new.public_send(:f)
rescue NoMethodError => e
  puts e.message
end
class OwnMethod
  def method(n) = "own #{n}"
  def bare = method(:g)
  private :method if ARGV.empty?
end
p OwnMethod.new.bare
begin
  OwnMethod.new.method(:h)
rescue NoMethodError => e
  puts e.message
end
class OwnSingletonMethod
  def singleton_method(n) = "own #{n}"
  def bare = singleton_method(:g)
  private :singleton_method if ARGV.empty?
end
p OwnSingletonMethod.new.bare
begin
  OwnSingletonMethod.new.singleton_method(:h)
rescue NoMethodError => e
  puts e.message
end
class OwnInstanceMethod
  def instance_method(n) = "own #{n}"
  def bare = instance_method(:g)
  private :instance_method if ARGV.empty?
end
p OwnInstanceMethod.new.bare
begin
  OwnInstanceMethod.new.instance_method(:h)
rescue NoMethodError => e
  puts e.message
end
