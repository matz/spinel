# A class method a module does not have, called in a block that `puts yield`
# runs: NoMethodError there, whether the block writes its value to a local,
# answers it, or the module's singleton class takes an empty module later
module SpmnReg
  def self.lock!
    class << self
      prepend(Module.new do
      end)
    end
  end
end
module Plain
end
def try
  puts yield
rescue => e
  p [e.class, e.message]
end
try { u = (SpmnReg.lazy(1)) }
try { u = SpmnReg.zork }
try { Plain.lazy(1) }
try { u = Plain.lazy(1); 2 }
def m = yield
begin
  p(m { u = Plain.lazy(1) })
rescue NoMethodError => e
  p e.message
end
