# `class << self; prepend(Module.new do ... end); end` in a class method mixes
# the module in when the method runs.
module SpmnReg
  def self.lazy(*) = "lazy"
  def self.register(x) = "register #{x}"
  def self.other = "other"

  def self.lock!
    class << self
      prepend(Module.new do
        def lazy(*)
          raise "#{name} is locked"
        end
        def register(x) = "locked #{x}"
      end)
    end
    self
  end
end

def spmn_try
  puts yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

2.times do
  spmn_try { SpmnReg.lazy(1) }
  spmn_try { SpmnReg.register(2) }
  spmn_try { SpmnReg.other }
  SpmnReg.lock!
end
SpmnReg.lock!   # a second module answers as the first does
spmn_try { SpmnReg.lazy(1) }

class SpmnInc
  def self.add!
    class << self
      include(Module.new { def added = "added to #{name}" })
    end
  end
end
p SpmnInc.respond_to?(:added)
SpmnInc.add!
puts SpmnInc.added
