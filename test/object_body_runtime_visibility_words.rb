# Visibility words of a reopened Object's body that the run decides: in an
# iterator's block (as many times as it runs, none where it runs none), under
# a condition either way. Calls, respond_to? with a literal or a computed
# name, private_method_defined? and receiverless calls follow the run.
class Object
  def oa = 1
  1.times { private :oa }
  def ob = 2
  0.times { private :ob }
  def oc = 3
  private :oc if ARGV.empty?
  def od = 4
  private :od unless ARGV.empty?
end
class Foo
  def run = [oa, ob, oc, od]
end
o = Object.new
%i[oa ob oc od].each do |m|
  p [m, (o.public_send(m) rescue :private), Object.private_method_defined?(m), o.respond_to?(m), 5.respond_to?(m), Foo.new.respond_to?(m)]
end
p((o.oa rescue :private), (o.ob rescue :private), (o.oc rescue :private), (o.od rescue :private))
p((Foo.new.oc rescue :private), ("s".od rescue :private))
p [oa, ob, oc, od]
p Foo.new.run
name = ARGV.empty? ? :oc : :od
p o.respond_to?(name)
p [5.respond_to?(:oa), 5.respond_to?(:ob), "s".respond_to?(:oc), Foo.new.respond_to?(:od), Foo.new.respond_to?(:oc, true)]
x = ARGV.empty? ? 5 : "s"
p [x.respond_to?(:ob), x.respond_to?(:oc), x.respond_to?(:od)]
