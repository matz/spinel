p [1].map { begin; break 1; ensure; break; end }
p [1].map { begin; break nil; ensure; break (begin; raise "x"; rescue; 3; end); end }
p [1].map { begin; break 1; ensure; break (begin; raise "x"; rescue; 3; end); end }
p [1, 2].map { |i| begin; (p :first; (p :second; next i)); ensure; p :done; end }
