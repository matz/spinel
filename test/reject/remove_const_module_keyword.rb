# A module keyword constant has no slot to flag.
module M; module Q; end; end
M.send(:remove_const, :Q)
