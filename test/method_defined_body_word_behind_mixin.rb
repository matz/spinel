# a mixin that may not have run, in front of a method that a method body makes private
module Mix
  def bt = "mix"
end
class Back
  def bt = "back"
  def self.shut = private(:bt)
end
class Front < Back; end
class Front; include Mix if ARGV.size > 5; end
Back.shut
p Front.method_defined?(:bt), Front.private_method_defined?(:bt)
p Front.new.respond_to?(:bt)
p((Front.new.bt rescue $!.class))
