fr = {a: 1}.freeze
begin; fr[:a] += 1; rescue => e; p e.class; end
begin; fr[:b] ||= 1; rescue => e; p e.class; end
p fr
