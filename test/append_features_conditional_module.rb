# A module whose one opening is under a condition the run decides, with an
# append_features of its own: a mixin that names it runs the hook, which
# decides the inclusion, as it does for a module opened unconditionally.
if ARGV.empty?
  module Quiet
    def self.append_features(b) = nil
    def x = 1
  end
end
class C; include Quiet; end
p C.include?(Quiet)
p (C.new.x rescue $!.class)
if ARGV.size < 100 then module NoSuper; def self.append_features(base) = nil; end end
class Fourth; include NoSuper; end
p Fourth.include?(NoSuper)
if ARGV.empty?
  module Loud
    def self.append_features(b)
      puts "af #{b}"
      super
    end
    def y = 2
  end
  class D; include Loud; end
  p D.include?(Loud), D.new.y
end
if ARGV.empty?
  module Half
    def self.append_features(b)
      super if b.name == "E1"
    end
    def z = 3
  end
end
class E1; include Half; end
class E2; include Half; end
p E1.include?(Half), (E1.new.z rescue $!.class), E2.include?(Half), (E2.new.z rescue $!.class)
