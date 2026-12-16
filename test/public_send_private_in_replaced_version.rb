# public_send of a private method, in a method defined under a condition
# while another class defines the name too, raises NoMethodError.
class K
  def go = 1
  def self.go = 1
end
class C
  def secret = :ok
  private :secret
  def go = public_send(:secret) if ARGV.empty?
  def self.secret = :ok
  private_class_method :secret
  if ARGV.empty?
    def self.go = public_send(:secret)
  end
  def pub = :pub
  def go2 = public_send(:pub) if ARGV.empty?
  def go2x = 1
end
class D < C; end
p((C.new.go rescue $!.class))
p((C.go rescue $!.class))
p((D.new.go rescue $!.class))
p C.new.go2
