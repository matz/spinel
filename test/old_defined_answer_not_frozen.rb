p defined?(puts).frozen?
p defined?(String).frozen?
x = defined?(puts)
begin; x << "!"; p x; rescue FrozenError => e; p e.class; end
