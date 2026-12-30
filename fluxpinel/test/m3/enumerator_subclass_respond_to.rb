# respond_to? of an instance of a subclass of Enumerator or OpenStruct finds the methods of the subclass
require "ostruct"
class Sub < Enumerator; def extra = 1; def respond_to_missing?(m, p = false) = m == :foo || super; private def hid = 2; end
s = Sub.new { |y| y << 1 }
%i[extra foo each hid nope with_index next to_a map].each { |m| print m, " ", s.respond_to?(m), " ", s.respond_to?(m, true), "\n" }
p s.method(:extra).call, s.public_send(:extra), s.singleton_class.instance_methods(false)
def s.one = 5
p s.respond_to?(:one), s.one, s.methods.include?(:extra)
e = [1].each
def e.two = 6
p e.respond_to?(:two), e.two
class Rec < OpenStruct
  def extra = 1
  private def hid = 2
end
r = Rec.new(a: 1)
%i[a b extra hid nope each_pair to_h].each { |m| print m, " ", r.respond_to?(m), " ", r.respond_to?(m, true), "\n" }
r.b = 2
p r.respond_to?(:b), r.respond_to?("extra")
def r.single = 3
p r.respond_to?(:single), r.respond_to?(:missing)
