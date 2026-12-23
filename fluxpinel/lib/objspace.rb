# objspace: ObjectSpace.memsize_of, from the library of the name in CRuby.
# The sizes are those of the runtime of spinel. The runtime keeps no index
# of its live objects, so the methods that walk the heap (memsize_of_all,
# count_objects_size, dump_all) and the tracing of allocations are absent.
module ObjectSpace
  module Memsize__
    native_func :of, [:any], :int, "fx_memsize_of"
  end

  def self.memsize_of(obj) = Memsize__.of(obj)
end
