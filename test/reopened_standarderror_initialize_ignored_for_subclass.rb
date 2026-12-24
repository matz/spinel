class StandardError; def initialize(m = "s") = super("S#{m}"); end
begin; raise RuntimeError; rescue => e; p e.message; end
begin; raise ArgumentError; rescue => e; p e.message; end
begin; raise ArgumentError, "q"; rescue => e; p e.message; end
