class Base
  def self.run
    p frozen?
    p freeze
    p frozen?
    p self.frozen?
  end
end
class Child < Base
end
Child.run
p Base.frozen?
p Child.frozen?

module M
  p frozen?
  p freeze { p :ignored }.equal?(self)
  p frozen?(&(p :passed; nil))
end

class Custom
  def self.freeze
    p :custom
  end

  def self.run
    freeze
    p frozen?
  end
end
Custom.run

class Coercer
  def to_proc
    proc {}
  end
end

class Check
  def run
    begin
      freeze(&(p :arg; !!true))
    rescue => e
      p e.class
    end
    p frozen?
  end
end
Check.new.run
