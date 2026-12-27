# A list of methods asked in a method's body ahead of remove_method: its argument is a flag, whatever it is.
class Lister; def self.lx = 1; end
class Listed < Lister; class << self; private :lx; end; end
def lists?(k) = k.singleton_methods(:other).include?(:lx)
p lists?(Listed), lists?(Lister)
begin
  class Listed; class << self; remove_method :lx; end; end
  p lists?(Listed)
rescue NameError
  p true
end
