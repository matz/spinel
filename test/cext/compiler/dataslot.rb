require_relative "dataslot"
obj = DataSlot.new
p obj.detach
GC.start
p obj.detach
