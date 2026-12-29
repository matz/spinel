# Builtin subclasses with an own === skip Kernel#=== and own == in case.
module Kernel
  def ===(o) = true
end

class LineLabel < String; end
class StrWithEq < String
  def ==(o) = true
end
class ArrSub < Array; end
class TimeSub < Time; end
class Plain; end

p [:line, case "a" when LineLabel.new("b") then :matched else :no end]
p [:str_eq, case "a" when StrWithEq.new("b") then :matched else :no end]
p [:obj, case "a" when Object.new then :matched else :no end]
p [:plain, case "a" when Plain.new then :matched else :no end]
p [:arr, case "a" when ArrSub.new then :matched else :no end]
p [:time, case "a" when TimeSub.utc(2020, 1, 1) then :matched else :no end]
