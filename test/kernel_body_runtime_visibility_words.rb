# Visibility words of a reopened Kernel's body that the run decides reach
# the methods every object answers: in an iterator's block (as many times
# as it runs, none where it runs none), under a condition either way.
module Kernel
  def ka = 1
  1.times { private :ka }
  def kb = 2
  0.times { private :kb }
  def kc = 3
  private :kc if ARGV.empty?
  def kd = 4
  private :kd unless ARGV.empty?
end
class Foo
  def run = [ka, kb, kc, kd]
end
o = Object.new
%i[ka kb kc kd].each do |m|
  p [m, (o.public_send(m) rescue :private), Kernel.private_method_defined?(m), o.respond_to?(m), 5.respond_to?(m)]
end
p((o.ka rescue :private), (o.kb rescue :private), (o.kc rescue :private), (o.kd rescue :private))
p [Kernel.private_method_defined?(:ka), Kernel.private_method_defined?(:kb), Kernel.private_method_defined?(:kc), Kernel.private_method_defined?(:kd)]
p [o.respond_to?(:ka), o.respond_to?(:kb), 5.respond_to?(:kc), Foo.new.respond_to?(:kd)]
p [ka, kb, kc, kd]
p Foo.new.run
