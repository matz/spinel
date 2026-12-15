# A declaration only yields to a method that its class can actually call.
class Noise
  def compiler_state_int(key) = key
  def self.compiler_state_str(key)
    p key
  end
end

class Ordinary < Noise
  compiler_state_str :ordinary
end

class Fields
  if RUBY_ENGINE == "ruby"
    def init_compiler_state
      @count = 0
      @label = +""
    end
    def dump_compiler_state_ir(buf)
      ir_emit_str(ir_emit_int(buf, "@count", @count), "@label", @label)
    end
  else
    compiler_state_int :count
    compiler_state_str :label
  end

  def ir_emit_int(buf, name, value, suffix = "!")
    buf + name + value.to_s + suffix
  end

  def ir_emit_str(buf, name, value, suffix = "?")
    GC.start
    buf + name + value + suffix
  end
end

fields = Fields.new
fields.init_compiler_state
p fields.dump_compiler_state_ir(+"")

module IncludedStateCall
  def compiler_state_int(key) = p(key)
  def call_state_int
    compiler_state_int :from_include
  end
end

class IncludedStateHost
  include IncludedStateCall
  p(Noise.new.instance_eval { compiler_state_int :from_ieval })
  def compiler_state_sa(key) = p(key)
  def call_state_sa
    compiler_state_sa :from_method
  end
end

host = IncludedStateHost.new
host.call_state_int
host.call_state_sa
