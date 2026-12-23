# An ||= after the removal would test the slot's old value.
module M; K = 'v'; end
M.send(:remove_const, :K)
module M; K ||= 7; end
p M::K
