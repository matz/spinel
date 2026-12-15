# Combined internal rescue/retry goto and escaping conditional return in super.
class SuperRetryRetBase
  def pick(flag)
    yield
    n = 0
    begin
      n += 1
      raise "e" if n == 1
    rescue
      retry
    end
    flag && (return "ok:#{n}")
    raise "boom:#{n}"
  end
end

class SuperRetryRetSub < SuperRetryRetBase
  def pick(flag)
    super(flag) { 0 } || "fallback"
  end
end

p SuperRetryRetSub.new.pick(true)
begin
  SuperRetryRetSub.new.pick(false)
rescue RuntimeError => e
  p e.message
end
