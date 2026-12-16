# The synthesized methods update the same instance and keep the result
# of each field emitter alive until the next emitter receives it.
class State
  if RUBY_ENGINE == "ruby"
    def init_compiler_state
      @count = 0
      @label = +""
    end
    def compiler_state_set_int(name, value)
      @count = value if name == "@count"
    end
    def compiler_state_set_str(name, value)
      @label = value if name == "@label"
    end
    def dump_compiler_state_ir(buf)
      ir_emit_str(ir_emit_int(buf, "@count", @count), "@label", @label)
    end
  else
    compiler_state_int :count
    compiler_state_str :label
  end

  def label
    @label
  end

  def ir_emit_int(buf, name, value)
    buf + name + value.to_s
  end

  def ir_emit_str(buf, name, value)
    GC.start
    buf + name + value
  end
end

state = State.new
state.init_compiler_state
p state.dump_compiler_state_ir(+"")
label = +"value"
state.compiler_state_set_str("@label", label)
state.compiler_state_set_str("@other", "ignored")
state.compiler_state_set_int("@count", 4)
label << "!"
p state.label
p state.dump_compiler_state_ir(+"state")
