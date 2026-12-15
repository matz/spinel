# Yielding super with conditional return inside nested logical expr before raise.
class SuperRetBase
  def pick(flag)
    yield
    flag && (return "ok")
    raise "boom"
  end
end

class SuperRetSub < SuperRetBase
  def pick(flag)
    super { 0 } || "fallback"
  end
end

p SuperRetSub.new.pick(true)
