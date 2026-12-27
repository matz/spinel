# A method defined by a computed name beside public_class_method :new, where Class#new is private.
class Class
  private
  def new(*) = :created
end
class K
  def self.make(name) = define_method(name) { 9 }
  public_class_method :new if ARGV.empty?
  def self.rename(to) = alias_method(to, :nine)
  def self.own(name) = define_singleton_method(name) { 7 }
end
p K.new
