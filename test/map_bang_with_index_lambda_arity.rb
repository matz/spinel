s = [1, 2]
begin; s.map!.with_index(&lambda { |x| x.to_s }); p s; rescue => e; p e.class; end
p s
t = [1, 2]
begin; t.map!.with_index(&:to_s.to_proc); p t; rescue => e; p e.class; end
p t
