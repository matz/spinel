h = {a: 1}
begin; raise "x", **h; rescue => e; p e.class, e.message; end
begin; raise ArgumentError, "m", **h; rescue => e; p e.class, e.message; end
