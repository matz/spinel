# A refine whose target a literal `const_set` made something other than a
# class raises TypeError: the refinement is refused.
class X; end
Object.send(:remove_const, :X)
Object.const_set(:X, 1)
module M
  refine X do
  end
end
