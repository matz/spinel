# A read after the removal would find the other constant.
V = 1
module M; V = 2; M.send(:remove_const, :V); p V; end
