# class_eval(&o.method(:m)) on a receiver a call answers: the Method keeps
# its own self and takes the receiver, evaluated once, in its place.
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
module Installer
  def self.install(k) = "#{self} installed into #{k}"
end
class Host
end
p Box.new(Host).v.class_eval(&Installer.method(:install))
$log = []
def pick(k)
  $log << :pick
  k
end
m = Installer.method(:install)
p pick(Host).module_eval(&m)
p pick(Host).class_eval(&Installer.method(:install))
p $log
