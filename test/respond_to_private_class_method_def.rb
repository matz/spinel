# A subclass can make one inherited private class method public.
class Made
  class << self
    def build = :built
    private def secret = "class secret"
    def later = 1
    private :later
  end
  private_class_method def self.closed = 3
  private_class_method def self.closed_too(a, b = 2)
    a + b
  end
  def self.reach = closed + closed_too(1)
end
class Below < Made
  public_class_method :closed
end
class Other
  def self.closed = :open
end
class Vault
  private def secret = :mine
end
class Opened < Vault
  public :secret
end
def ask(x, name) = [x.respond_to?(name), x.respond_to?(name, true)]
def call(x, name)
  x.public_send(name)
rescue NoMethodError => e
  e.message
end
[Made, Below, Other].each do |k|
  %i[build secret later closed closed_too reach].each { |n| p [k, n, *ask(k, n)] }
  p call(k, :closed), call(k, :secret)
end
p Made.reach, Made.send(:closed), Below.closed
p ask(Vault.new, :secret), ask(Opened.new, :secret)
