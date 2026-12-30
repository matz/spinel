require_relative "objdata"

h = ObjData.make
p h.class, ObjData.data?(h), ObjData.data?(Object.new)
p ObjData.swap(h, +"first"), ObjData.swap(nil, +"shared")
h.instance_variable_set(:@note, +"kept")
2000.times { ObjData.make }
GC.start
p ObjData.swap(h, 2), ObjData.swap(nil, 3), h.instance_variable_get(:@note)
p ObjData.freed?
begin
  ObjData.swap(Object.new, nil)
rescue TypeError
  p :wrong_type
end
# CRuby 4.0 crashes when it collects a copy, which has the instance variables and no data.
if RUBY_ENGINE == "spinel"
  [h.dup, h.clone].each do |copy|
    raise "copy" unless copy.class == Object && ObjData.data?(copy) && copy.instance_variable_get(:@note) == "kept"
    begin
      ObjData.swap(copy, 4)
      raise "the copy has data"
    rescue TypeError
    end
  end
  raise "original" unless ObjData.swap(h, 5) == 2
  200.times { ObjData.make.dup }
  200.times { ObjData.make.clone }
  GC.start
  raise "a holder was freed twice" if ObjData.count_twice > 0
end
