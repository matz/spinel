module CgiV
  class PV; end
end
begin
  raise NameError
rescue NameError
  class CgiR
    include CgiV
  end
end
p CgiR.const_get(:PV)
if ARGV.size < 99
  class CgiT
    def hi = 1
    include CgiV
  end
end
p CgiT.const_get(:PV)
[1].each do
  class CgiU
    include CgiV
  end
end
p CgiU.const_get(:PV)
class CgiPV; end
begin
  class CgiW
    raise "stop" if ARGV.size < 99
    include CgiV
  end
rescue RuntimeError
end
begin
  p CgiW.const_get(:PV)
rescue NameError => e
  p e.message
end
begin
  class LtrR
    include LtrLater
  end
rescue NameError
end
module LtrLater
  class PV; end
end
begin
  p LtrR.const_get(:PV)
rescue NameError => e
  p e.message
end
begin
  class LtrS
    include LtrInRescue
  end
rescue NameError
  module LtrInRescue
    class PV; end
  end
end
begin
  p LtrS.const_get(:PV)
rescue NameError => e
  p e.message
end
class LtrKlass
  class PV; end
end
begin
  class LtrT
    include LtrKlass
  end
rescue TypeError
end
begin
  p LtrT.const_get(:PV)
rescue NameError => e
  p e.message
end
begin
  raise NameError
rescue NameError
  module LtrSameV
    class PV; end
  end
  class LtrSameR
    include LtrSameV
  end
end
p LtrSameR.const_get(:PV)
