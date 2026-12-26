# A method body that asks a class about its class method, called before
# and after `class << self; remove_method :m; end`: the answer changes at
# the remove, and a superclass's method of the name shows through it.

class RsBase
  def self.lbl = :base
end
class RsKid < RsBase
  def self.lbl = 1
  def self.other = 2
end
class RsLone
  def self.m = 1
end

def probe
  [RsKid.respond_to?(:lbl), RsKid.singleton_methods(false).sort, RsKid.lbl, RsKid.respond_to?(:other),
   RsLone.respond_to?(:m), RsLone.singleton_methods(false)]
end

p probe
class RsKid
  class << self
    remove_method :lbl
  end
end
class RsLone
  class << self
    remove_method :m
  end
end
p probe
class RsBase
  class << self
    remove_method :lbl
  end
end
p [RsKid.respond_to?(:lbl), (RsKid.lbl rescue $!.class)]
