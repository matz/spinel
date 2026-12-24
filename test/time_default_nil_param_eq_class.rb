def eq(t = nil) = t == nil
def cls(t = nil) = t.class
def isa(t = nil) = t.is_a?(Time)
p eq(Time.at(0)), eq
p cls(Time.at(0)), cls
p isa(Time.at(0)), isa
