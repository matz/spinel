# public_send on main reads the visibility main's singleton method has at
# the call: a private or protected one raises NoMethodError, inside a rescue
# modifier's or a begin's frame, and a public one runs; send runs them all.
def self.secret = :s
def self.prot = :pr
def self.open_m(a = 1) = [:open, a]
class << self
  private :secret
  protected :prot
end
x = (public_send(:secret) rescue :r)
p x
p((public_send(:prot) rescue :rp))
p public_send(:open_m, 2)
p send(:secret), send(:prot)
begin
  public_send(:secret)
rescue NoMethodError => e
  p [e.class, e.name, e.receiver.equal?(self)]
end
y = begin
  self.public_send(:prot)
rescue NoMethodError
  :rb
ensure
  p :ens
end
p y
def tail_m(o) = (o.public_send(:secret) rescue :tail)
p tail_m(self)
p [(public_send(:secret) rescue 1), (public_send(:prot) rescue 2)]
class << self
  public :secret
end
p public_send(:secret)
p((public_send(:missing_m) rescue :miss))
def self.word_maybe = :w
if ARGV.empty?
  class << self; private :word_maybe; end
end
p((public_send(:word_maybe) rescue :rw))
