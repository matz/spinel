module M
  def one = 1
  alias two one
end
class Foo
  def self.go!
    extend M
  end
  def b = 1 if ARGV[1]
end
p Foo.respond_to?(:two) { |b| b }, Foo.respond_to?(:one) { 1 }
p Foo.new.respond_to?(:b) { }, respond_to?(:b) { }
Foo.go! if ARGV[0]
p Foo.respond_to?(:two) { |b| b }, Foo.respond_to?(:one, true) { 1 }
