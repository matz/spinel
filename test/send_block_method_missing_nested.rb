# A send with a block to a class whose method_missing answers the name,
# nested in its own block three deep, and the names the method_missing
# raises for.

class Slate
  def initialize = @history = []
  attr_reader :history

  def method_missing(sym, *)
    case sym
    when :log_running
      @history << "running"
    when :wrap_outer, :wrap_middle, :wrap_inner
      @history << sym.to_s
      yield
      @history << "un#{sym}"
    else
      super
    end
    nil
  end

  def respond_to_missing?(sym, priv = false) = sym.to_s.start_with?("log_", "wrap_") || super
end

def call_named(target, name, &block) = target.send(name, &block)

s = Slate.new
call_named(s, :wrap_outer) do
  call_named(s, :wrap_middle) do
    call_named(s, :wrap_inner) { call_named(s, :log_running) }
  end
end
p s.history

begin
  call_named(s, :nothing_here) { }
rescue NoMethodError => e
  p e.message
end
p s.respond_to?(:wrap_outer), s.respond_to?(:nothing_here)
