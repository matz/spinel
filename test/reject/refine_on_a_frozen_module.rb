# A refine on a module frozen before it runs raises FrozenError: the call
# stays, and the refinement is refused.
module M
  freeze
  refine Integer do
  end
end
