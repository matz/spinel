# object_space.rb -- ObjectSpace.each_object of classes and modules.
#
# The runtime keeps no index of its live objects, so spinel has no
# each_object. Fluxpinel has a table of its classes and modules, which
# answers each_object(Class), each_object(Module) and each_object of a
# singleton class (the subclasses of a class). Another argument, and none,
# is a NotImplementedError. Fluxpinel loads this file with ObjectSpace
# (fx_autoload_ran of src/load.c).
module ObjectSpace
  module Classes__
    native_func :list, [:any], :any, "fx_class_list"
  end

  def self.each_object(mod = (every = true), &blk)
    raise TypeError, "class or module required" unless every || Module === mod
    if every || !(mod <= Module)
      raise NotImplementedError, "ObjectSpace.each_object of #{every ? "every object" : mod}: only classes and modules have a list"
    end
    return to_enum(:each_object, mod) unless blk
    found = Classes__.list(mod)
    found.each(&blk)
    found.size
  end
end
